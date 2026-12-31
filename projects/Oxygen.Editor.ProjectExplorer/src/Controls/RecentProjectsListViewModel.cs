// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Collections;
using System.Collections.ObjectModel;
using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using CommunityToolkit.WinUI.Collections;
using DroidNet.Collections;
using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;
using Oxygen.Editor.Data.Kept;
using Oxygen.Editor.Data.Settings;
using Oxygen.Editor.ProjectExplorer.Projects;
using Oxygen.Editor.Projects;

namespace Oxygen.Editor.ProjectExplorer.Controls;

/// <summary>
/// ViewModel for the recent projects list control.
/// Manages the transformation of source IProjectInfo collection into displayable ProjectItemWithThumbnail items
/// using DynamicObservableCollection.TransformComponent() to automatically track changes.
/// </summary>
/// <remarks>The order of the list and the widths of its columns are kept for the user.</remarks>
internal partial class RecentProjectsListViewModel : ObservableObject
{
    /// <summary>The application-wide identity of the list's order and widths in the editor database.</summary>
    internal static readonly SettingKey<Preferences> Key = new("ProjectExplorer", "RecentProjects");

    private readonly IProjectExplorerService projectExplorer;
    private readonly KeptState<Preferences> kept;
    private readonly ILogger logger;
    private readonly ProjectItemWithThumbnail.ByNameComparer byNameComparer = new();
    private readonly ProjectItemWithThumbnail.ByLastUsedOnComparer byLastUsedComparer = new();
    private RecentProjectsOrder order;
    private bool isDescending = true;
    private bool isShowingKept;
    private DynamicObservableCollection<RecentProjectEntry, ProjectItemWithThumbnail>? transformedItems;
    private ObservableCollection<RecentProjectEntry>? sourceProjects;

    // Column widths
    private double nameColumnWidth = 400.0;
    private double dateColumnWidth = 150.0;

    /// <summary>
    /// Initializes a new instance of the <see cref="RecentProjectsListViewModel"/> class.
    /// </summary>
    /// <param name="projectExplorer">The project explorer service.</param>
    /// <param name="defaultThumbnailUri">The default thumbnail URI to use when no thumbnail is available.</param>
    /// <param name="states">Keeps the order and the widths from one start to the next.</param>
    /// <param name="loggerFactory">
    ///     The <see cref="ILoggerFactory" /> used to obtain an <see cref="ILogger" />. If the logger
    ///     cannot be obtained, a <see cref="NullLogger" /> is used silently.
    /// </param>
    public RecentProjectsListViewModel(IProjectExplorerService projectExplorer, string defaultThumbnailUri, KeptStates states, ILoggerFactory? loggerFactory = null)
    {
        this.logger = loggerFactory?.CreateLogger<RecentProjectsListViewModel>() ?? NullLogger<RecentProjectsListViewModel>.Instance;

        this.projectExplorer = projectExplorer;
        this.DefaultThumbnailUri = defaultThumbnailUri;
        this.ItemsView = new AdvancedCollectionView(new ObservableCollection<ProjectItemWithThumbnail>(), isLiveShaping: true);
        this.ShowOrder();

        this.kept = states.ForUser(Key);
        this.Loading = this.LoadAsync();

        this.LogInitialized(this.ItemsView.Source?.GetHashCode());
    }

    /// <summary>
    /// Event invoked when a project item is activated in the ViewModel.
    /// </summary>
    public event EventHandler<RecentProjectActivatedEventArgs>? ItemActivated;

    [ObservableProperty]
    public partial ProjectItemWithThumbnail? SelectedProject { get; set; }

    /// <summary>
    /// Gets or sets the default thumbnail URI.
    /// </summary>
    [ObservableProperty]
    public partial string DefaultThumbnailUri { get; set; } = string.Empty;

    /// <summary>
    /// Gets or sets the collection view for the items.
    /// </summary>
    [ObservableProperty]
    public partial AdvancedCollectionView ItemsView { get; set; } = null!;

    /// <summary>
    /// Gets a value indicating whether a project activation is in progress.
    /// </summary>
    [NotifyPropertyChangedFor(nameof(IsNotBusy))]
    [ObservableProperty]
    public partial bool IsBusy { get; set; }

    /// <summary>
    /// Gets a value indicating whether no project activation is currently in progress.
    /// </summary>
    public bool IsNotBusy => !this.IsBusy;

    /// <summary>
    /// Gets or sets the pixel width of the name column.
    /// </summary>
    public double NameColumnWidth
    {
        get => this.nameColumnWidth;
        set
        {
            if (this.SetProperty(ref this.nameColumnWidth, Math.Max(48.0, value)))
            {
                this.Keep();
            }
        }
    }

    /// <summary>
    /// Gets or sets the pixel width of the date column.
    /// </summary>
    public double DateColumnWidth
    {
        get => this.dateColumnWidth;
        set
        {
            if (this.SetProperty(ref this.dateColumnWidth, Math.Max(48.0, value)))
            {
                this.Keep();
            }
        }
    }

    /// <summary>Gets the load of the kept order and widths. It never fails.</summary>
    internal Task Loading { get; }

    /// <summary>
    /// Sets the source collection of recent projects and transforms them for display.
    /// The transformation uses DynamicObservableCollection.TransformComponent() to automatically track changes.
    /// AdvancedCollectionView automatically reflects these changes with sorting/filtering.
    /// </summary>
    /// <param name="sourceProjects">The source collection of recent projects to display.</param>
    public void SetRecentProjects(ObservableCollection<RecentProjectEntry>? sourceProjects)
    {
        this.transformedItems?.Dispose();

        if (sourceProjects is null)
        {
            this.sourceProjects = null;
            this.ItemsView.Source = new ObservableCollection<ProjectItemWithThumbnail>();
            return;
        }

        this.sourceProjects = sourceProjects;

        // Create transformed collection that auto-tracks source changes.
        // TransformComponent() handles all collection change notifications automatically.
        this.transformedItems = sourceProjects.Transform(
            p => ProjectItemWithThumbnail.Create(p, this.DefaultThumbnailUri));

        // Set the transformed collection as the source for AdvancedCollectionView.
        // AdvancedCollectionView will automatically apply sorting and live shaping
        // as items are added/removed/modified in the transformed collection.
        this.ItemsView.Source = this.transformedItems;
    }

    /// <summary>
    /// Re-enables activation after command execution completes (success or failure).
    /// </summary>
    public void ResetActivationState() => this.IsBusy = false;

    private async Task LoadAsync()
    {
        if (await this.kept.LoadAsync().ConfigureAwait(true) is not { } stored)
        {
            return;
        }

        this.isShowingKept = true;
        this.order = Enum.IsDefined(stored.Order) ? stored.Order : RecentProjectsOrder.LastUsed;
        this.isDescending = stored.IsDescending;
        this.ShowOrder();
        this.NameColumnWidth = double.IsFinite(stored.NameWidth) ? stored.NameWidth : this.NameColumnWidth;
        this.DateColumnWidth = double.IsFinite(stored.DateWidth) ? stored.DateWidth : this.DateColumnWidth;
        this.isShowingKept = false;
    }

    private void Keep()
    {
        if (!this.isShowingKept)
        {
            this.kept.Keep(new Preferences(this.order, this.isDescending, this.NameColumnWidth, this.DateColumnWidth));
        }
    }

    private void ShowOrder()
    {
        IComparer comparer = this.order is RecentProjectsOrder.Name ? this.byNameComparer : this.byLastUsedComparer;
        this.ItemsView.SortDescriptions.Clear();
        this.ItemsView.SortDescriptions.Add(new SortDescription(this.isDescending ? SortDirection.Descending : SortDirection.Ascending, comparer));
    }

    /// <summary>
    /// Command to activate a project item. Sets IsBusy to true while executing.
    /// </summary>
    [RelayCommand]
    private void ActivateProject(ProjectItemWithThumbnail? item)
    {
        if (item is null)
        {
            return;
        }

        this.LogActivatingProject(item.DisplayName);
        this.IsBusy = true;
        this.ItemActivated?.Invoke(this, new RecentProjectActivatedEventArgs(item));
    }

    [RelayCommand]
    private async Task RemoveProjectAsync(ProjectItemWithThumbnail? item)
    {
        if (item is null)
        {
            return;
        }

        await this.projectExplorer.RemoveRecentProjectAsync(item.Entry.Name, item.Entry.Location).ConfigureAwait(true);
        _ = this.sourceProjects?.Remove(item.Entry);
    }

    /// <summary>
    /// Toggles the sorting of the recent projects list by name.
    /// </summary>
    [RelayCommand]
    private void ToggleSortByName() => this.ToggleOrder(RecentProjectsOrder.Name, startsDescending: false);

    /// <summary>
    /// Toggles the sorting of the recent projects list by last used date.
    /// </summary>
    [RelayCommand]
    private void ToggleSortByLastUsedOn() => this.ToggleOrder(RecentProjectsOrder.LastUsed, startsDescending: true);

    // The column that orders the list already reverses it.
    private void ToggleOrder(RecentProjectsOrder column, bool startsDescending)
    {
        this.isDescending = this.order == column ? !this.isDescending : startsDescending;
        this.order = column;
        this.ShowOrder();
        this.Keep();
        this.LogOrder(this.order, this.isDescending, this.ItemsView.Count);
    }

    /// <summary>The stored order and widths.</summary>
    /// <param name="Order">What orders the list.</param>
    /// <param name="IsDescending">Whether the order is reversed.</param>
    /// <param name="NameWidth">The width of the column of names.</param>
    /// <param name="DateWidth">The width of the column of dates.</param>
    internal sealed record Preferences(RecentProjectsOrder Order, bool IsDescending, double NameWidth, double DateWidth);
}
