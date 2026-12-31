// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.ComponentModel;
using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using Oxygen.Editor.Assets;
using Oxygen.Editor.ContentExplorer.Panes.Assets;
using Oxygen.Editor.Data.Kept;
using Oxygen.Editor.Data.Settings;
using Oxygen.Editor.Projects;

namespace Oxygen.Editor.ContentExplorer;

/// <summary>
/// How the browser presents results: view, order, tile size, the details pane and the widths of the panes. It is the user's, in
/// every project, and never authored data.
/// </summary>
public sealed partial class AssetBrowserPresentation : ObservableObject
{
    /// <summary>The smallest tile edge, in pixels.</summary>
    public const double MinTileSize = 96;

    /// <summary>The largest tile edge, in pixels.</summary>
    public const double MaxTileSize = 256;

    /// <summary>The narrowest the sources pane can be, in pixels.</summary>
    public const double MinSourcesWidth = 160;

    /// <summary>The widest the sources pane can be, in pixels.</summary>
    public const double MaxSourcesWidth = 480;

    /// <summary>The narrowest the details pane can be, in pixels.</summary>
    public const double MinDetailsWidth = 160;

    /// <summary>The version of the record that this editor reads and writes.</summary>
    internal const int CurrentVersion = 1;

    /// <summary>The application-wide identity of the presentation in the editor database.</summary>
    internal static readonly SettingKey<Record> Key = new("ContentExplorer", "Presentation");

    private KeptState<Record>? kept;
    private Record? last;

    /// <summary>Occurs once after the result order changes.</summary>
    public event EventHandler? SortChanged;

    /// <summary>Gets or sets the field results are ordered by.</summary>
    [ObservableProperty]
    [NotifyPropertyChangedFor(nameof(SortLabel))]
    public partial AssetSortField SortField { get; set; } = AssetSortField.Name;

    /// <summary>Gets or sets a value indicating whether results run from the largest value to the smallest.</summary>
    [ObservableProperty]
    public partial bool SortDescending { get; set; }

    /// <summary>Gets or sets the tile edge, in pixels.</summary>
    [ObservableProperty]
    public partial double TileSize { get; set; } = 160;

    /// <summary>Gets or sets a value indicating whether the details pane is shown.</summary>
    [ObservableProperty]
    public partial bool IsDetailsPaneOpen { get; set; } = true;

    /// <summary>Gets or sets the width of the sources pane, in pixels.</summary>
    [ObservableProperty]
    public partial double SourcesWidth { get; set; } = 240;

    /// <summary>Gets or sets the width of the details pane while it is shown, in pixels.</summary>
    [ObservableProperty]
    public partial double DetailsWidth { get; set; } = 300;

    /// <summary>Gets or sets the results view.</summary>
    [ObservableProperty]
    [NotifyPropertyChangedFor(nameof(IsTilesView), nameof(IsListView), nameof(IsDetailsView))]
    public partial AssetBrowserView View { get; set; }

    /// <summary>Gets a value indicating whether results show as tiles.</summary>
    public bool IsTilesView => this.View == AssetBrowserView.Tiles;

    /// <summary>Gets a value indicating whether results show as a list.</summary>
    public bool IsListView => this.View == AssetBrowserView.List;

    /// <summary>Gets a value indicating whether results show as a table.</summary>
    public bool IsDetailsView => this.View == AssetBrowserView.Details;

    /// <summary>Gets the user-facing name of the sort field.</summary>
    public string SortLabel => GetLabel(this.SortField);

    /// <summary>Returns the user-facing name of a sort field.</summary>
    /// <param name="field">The sort field.</param>
    /// <returns>The field's label.</returns>
    public static string GetLabel(AssetSortField field) => field switch
    {
        AssetSortField.Type => "Type",
        AssetSortField.Status => "Status",
        AssetSortField.Location => "Location",
        AssetSortField.Size => "Size",
        AssetSortField.Modified => "Modified",
        _ => "Name",
    };

    /// <summary>Shows results as the user left them, and keeps every change from then on.</summary>
    /// <param name="states">Keeps the record from one start to the next.</param>
    /// <returns>A task that completes when the kept presentation is shown. It never fails.</returns>
    public async Task KeepInAsync(KeptStates states)
    {
        ArgumentNullException.ThrowIfNull(states);
        var state = states.ForUser(Key, new KeptStateOptions<Record> { IsUsable = static stored => stored.Version == CurrentVersion });
        if (await state.LoadAsync().ConfigureAwait(true) is { } stored)
        {
            this.Show(stored);
        }

        this.last = this.Capture();
        this.kept = state;
    }

    /// <summary>Orders rows by the current field and direction, ties by name and then identity.</summary>
    /// <param name="items">The rows to order.</param>
    /// <param name="project">The project that holds the rows' files, read when sorting by size or change time.</param>
    /// <returns>The ordered rows.</returns>
    public IReadOnlyList<AssetEntry> Sort(IEnumerable<AssetEntry> items, ProjectContext project)
    {
        ArgumentNullException.ThrowIfNull(items);
        ArgumentNullException.ThrowIfNull(project);
        var keyed = items.Select(item => (Item: item, Facts: this.SortField is AssetSortField.Size or AssetSortField.Modified ? AssetFileFacts.Read(project, item) : default)).ToList();
        keyed.Sort((left, right) =>
        {
            var order = this.CompareField(left.Item, left.Facts, right.Item, right.Facts);
            if (order == 0)
            {
                order = StringComparer.CurrentCultureIgnoreCase.Compare(left.Item.DisplayName, right.Item.DisplayName);
            }

            if (order == 0)
            {
                order = StringComparer.OrdinalIgnoreCase.Compare(left.Item.Identity.VirtualPath, right.Item.Identity.VirtualPath);
            }

            return order;
        });
        return [.. keyed.Select(static entry => entry.Item)];
    }

    /// <inheritdoc/>
    protected override void OnPropertyChanged(PropertyChangedEventArgs e)
    {
        base.OnPropertyChanged(e);
        if (this.kept is { } state && this.Capture() is var now && now != this.last)
        {
            this.last = now;
            state.Keep(now);
        }
    }

    partial void OnSortFieldChanged(AssetSortField value) => this.SortChanged?.Invoke(this, EventArgs.Empty);

    partial void OnSortDescendingChanged(bool value) => this.SortChanged?.Invoke(this, EventArgs.Empty);

    partial void OnTileSizeChanged(double value)
    {
        var clamped = Math.Clamp(double.IsFinite(value) ? value : MinTileSize, MinTileSize, MaxTileSize);
        if (clamped != value)
        {
            this.TileSize = clamped;
        }
    }

    partial void OnSourcesWidthChanged(double value)
    {
        var clamped = Math.Clamp(double.IsFinite(value) ? value : MinSourcesWidth, MinSourcesWidth, MaxSourcesWidth);
        if (clamped != value)
        {
            this.SourcesWidth = clamped;
        }
    }

    partial void OnDetailsWidthChanged(double value)
    {
        var clamped = Math.Max(double.IsFinite(value) ? value : MinDetailsWidth, MinDetailsWidth);
        if (clamped != value)
        {
            this.DetailsWidth = clamped;
        }
    }

    // Missing values (no file, unknown status) always sort last, whatever the direction.
    private static int CompareMissingLast<T>(T? left, T? right, bool descending)
        where T : struct, IComparable<T>
        => (left, right) switch
        {
            (null, null) => 0,
            (null, _) => 1,
            (_, null) => -1,
            _ => descending ? right!.Value.CompareTo(left!.Value) : left!.Value.CompareTo(right!.Value),
        };

    private static string GetFolder(AssetEntry item)
    {
        var path = item.DisplayPath.Replace('\\', '/');
        var slash = path.LastIndexOf('/');
        return slash <= 0 ? "/" : path[..slash];
    }

    private Record Capture() => new(
        CurrentVersion,
        this.View,
        this.SortField,
        this.SortDescending,
        this.TileSize,
        this.IsDetailsPaneOpen,
        this.SourcesWidth,
        this.DetailsWidth);

    private void Show(Record stored)
    {
        this.View = Enum.IsDefined(stored.View) ? stored.View : AssetBrowserView.Tiles;
        this.SortField = Enum.IsDefined(stored.SortField) ? stored.SortField : AssetSortField.Name;
        this.SortDescending = stored.SortDescending;
        this.TileSize = stored.TileSize;
        this.IsDetailsPaneOpen = stored.IsDetailsPaneOpen;
        this.SourcesWidth = stored.SourcesWidth;
        this.DetailsWidth = stored.DetailsWidth;
    }

    private int CompareField(AssetEntry left, AssetFileFacts leftFacts, AssetEntry right, AssetFileFacts rightFacts)
    {
        var sign = this.SortDescending ? -1 : 1;
        return this.SortField switch
        {
            AssetSortField.Type => sign * StringComparer.CurrentCultureIgnoreCase.Compare(left.TypeDisplayName, right.TypeDisplayName),
            AssetSortField.Status => sign * StringComparer.CurrentCultureIgnoreCase.Compare(left.PrimaryBadge, right.PrimaryBadge),
            AssetSortField.Location => sign * StringComparer.CurrentCultureIgnoreCase.Compare(GetFolder(left), GetFolder(right)),
            AssetSortField.Size => CompareMissingLast(leftFacts.Size, rightFacts.Size, this.SortDescending),
            AssetSortField.Modified => CompareMissingLast(leftFacts.Modified, rightFacts.Modified, this.SortDescending),
            _ => sign * StringComparer.CurrentCultureIgnoreCase.Compare(left.DisplayName, right.DisplayName),
        };
    }

    [RelayCommand]
    private void OrderBy(AssetSortField field) => this.SortField = field;

    [RelayCommand]
    private void OrderAscending() => this.SortDescending = false;

    [RelayCommand]
    private void OrderDescending() => this.SortDescending = true;

    // A column header: a new field sorts ascending, the current field reverses.
    [RelayCommand]
    private void SortBy(AssetSortField field)
    {
        if (this.SortField == field)
        {
            this.SortDescending = !this.SortDescending;
            return;
        }

        this.SortField = field;
        this.SortDescending = false;
    }
    /// <summary>The stored presentation.</summary>
    /// <param name="Version">The version of the record.</param>
    /// <param name="View">The results view.</param>
    /// <param name="SortField">The field results are ordered by.</param>
    /// <param name="SortDescending">Whether the order is reversed.</param>
    /// <param name="TileSize">The tile edge.</param>
    /// <param name="IsDetailsPaneOpen">Whether the details pane is shown.</param>
    /// <param name="SourcesWidth">The width of the sources pane.</param>
    /// <param name="DetailsWidth">The width of the details pane.</param>
    internal sealed record Record(
        int Version,
        AssetBrowserView View,
        AssetSortField SortField,
        bool SortDescending,
        double TileSize,
        bool IsDetailsPaneOpen,
        double SourcesWidth,
        double DetailsWidth);
}
