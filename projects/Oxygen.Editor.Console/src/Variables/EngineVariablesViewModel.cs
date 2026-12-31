// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Collections.ObjectModel;
using System.ComponentModel;
using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using Oxygen.Editor.Data.Kept;
using Oxygen.Editor.Data.Settings;
using Oxygen.Editor.LivePreview.Consoles;
using Oxygen.Editor.Runtime.RemoteControl;

namespace Oxygen.Editor.Console.Variables;

/// <summary>
/// The variables of the engine that is the target, in a section for each domain: those that match a search, all of them or
/// only the changed ones.
/// </summary>
/// <remarks>
/// What it shows is known already: it asks the engine nothing. Which sections are open, and whether only the changed variables
/// show, is the user's, in every project; a search ends with the window. It is used on the UI thread.
/// </remarks>
internal sealed partial class EngineVariablesViewModel : ObservableObject, IDisposable
{
    /// <summary>The application-wide identity of what the window shows in the editor database.</summary>
    internal static readonly SettingKey<Preferences> Key = new("Console", "EngineVariables");

    private readonly Func<Task> startEngine;
    private readonly KeptState<Preferences> kept;
    private readonly Dictionary<string, EngineVariableCard> cards = [with(StringComparer.Ordinal)];

    // The domains whose sections the author has open while nothing is searched.
    private readonly HashSet<string> open = [with(StringComparer.Ordinal), "vtx"];
    private EngineConsole shown;
    private bool wasFiltering;
    private bool isArranging;
    private bool isShowingKept;

    /// <summary>Initializes a new instance of the <see cref="EngineVariablesViewModel"/> class.</summary>
    /// <param name="consoles">The consoles of the session's engines.</param>
    /// <param name="startEngine">Starts the engine that draws the viewports, when it has stopped.</param>
    /// <param name="states">Keeps how the user left the window from one start to the next.</param>
    public EngineVariablesViewModel(EngineConsoles consoles, Func<Task> startEngine, KeptStates states)
    {
        ArgumentNullException.ThrowIfNull(consoles);
        ArgumentNullException.ThrowIfNull(states);
        this.Consoles = consoles;
        this.startEngine = startEngine;
        this.shown = consoles.Current;
        consoles.KnowledgeChanged += this.OnKnowledgeChanged;
        consoles.PropertyChanged += this.OnConsolesPropertyChanged;
        this.Refresh();
        this.kept = states.ForUser(Key, new KeptStateOptions<Preferences> { IsUsable = static stored => stored.OpenDomains is not null });
        this.Loading = this.LoadAsync();
    }

    /// <summary>Gets the consoles of the session's engines, and which one is the target.</summary>
    public EngineConsoles Consoles { get; }

    /// <summary>Gets or sets a part of the name or the help of the variables to show; empty for all.</summary>
    [ObservableProperty]
    public partial string Search { get; set; } = string.Empty;

    /// <summary>Gets or sets a value indicating whether only the changed variables show.</summary>
    [ObservableProperty]
    public partial bool OnlyChanged { get; set; }

    /// <summary>Gets the sections that have something to show.</summary>
    public ObservableCollection<EngineVariableSection> Sections { get; } = [];

    /// <summary>Gets what there is to say when no variable shows, or <see langword="null"/>.</summary>
    [ObservableProperty]
    [NotifyPropertyChangedFor(nameof(HasNotice))]
    public partial EngineVariablesNotice? Notice { get; private set; }

    /// <summary>Gets a value indicating whether there is something to say in the place of the variables.</summary>
    public bool HasNotice => this.Notice is not null;

    /// <summary>Gets how many variables of the target are changed.</summary>
    [ObservableProperty]
    [NotifyPropertyChangedFor(nameof(OnlyChangedToolTip))]
    [NotifyPropertyChangedFor(nameof(ResetQuestion))]
    [NotifyCanExecuteChangedFor(nameof(ResetAllCommand))]
    [NotifyPropertyChangedFor(nameof(HasChanges))]
    public partial int ChangedCount { get; private set; }

    /// <summary>Gets a value indicating whether a variable of the target is changed.</summary>
    public bool HasChanges => this.ChangedCount > 0;

    /// <summary>Gets what the filter for the changed ones says of itself, and how many there are.</summary>
    public string OnlyChangedToolTip => this.HasChanges ? $"Show only the changed variables ({this.ChangedCount})" : "Show only the changed variables";

    /// <summary>Gets what is asked before all of them are reset: how many, and of which engine.</summary>
    public string ResetQuestion
    {
        get
        {
            var engine = this.Consoles.Target == EngineTarget.Game ? "the game" : "the editor's engine";
            return this.ChangedCount == 1
                ? $"Reset 1 variable of {engine} to its default?"
                : $"Reset {this.ChangedCount} variables of {engine} to their defaults?";
        }
    }

    /// <summary>Gets the load of the kept state. It never fails.</summary>
    internal Task Loading { get; }

    private bool IsFiltering => this.OnlyChanged || !string.IsNullOrWhiteSpace(this.Search);

    /// <summary>Shows only what is changed in the engine that draws the viewports.</summary>
    public void ShowChangedOfEditor()
    {
        this.Consoles.Target = EngineTarget.Editor;
        this.Search = string.Empty;
        this.OnlyChanged = true;
    }

    /// <inheritdoc/>
    public void Dispose()
    {
        this.Consoles.KnowledgeChanged -= this.OnKnowledgeChanged;
        this.Consoles.PropertyChanged -= this.OnConsolesPropertyChanged;
    }

    partial void OnSearchChanged(string value) => this.Refresh();

    partial void OnOnlyChangedChanged(bool value)
    {
        this.Refresh();
        this.Keep();
    }

    [RelayCommand(CanExecute = nameof(HasChanges))]
    private Task ResetAllAsync()
        => Task.WhenAll(this.Consoles.ChangedIn(this.Consoles.Target).Select(variable => this.cards[variable.Name].ResetCommand.ExecuteAsync(parameter: null)));

    [RelayCommand]
    private void ShowAll()
    {
        this.Search = string.Empty;
        this.OnlyChanged = false;
    }

    [RelayCommand]
    private Task StartEngineAsync() => this.startEngine();

    private void Keep()
    {
        if (!this.isShowingKept)
        {
            this.kept.Keep(new Preferences(this.OnlyChanged, [.. this.open]));
        }
    }

    private async Task LoadAsync()
    {
        if (await this.kept.LoadAsync().ConfigureAwait(true) is not { } stored)
        {
            return;
        }

        this.open.Clear();
        this.open.UnionWith(stored.OpenDomains);
        this.isShowingKept = true;
        this.OnlyChanged = stored.OnlyChanged;
        this.isShowingKept = false;

        // The sections that show already were made before it was known which are open.
        this.isArranging = true;
        foreach (var section in this.Sections)
        {
            section.IsExpanded = this.IsFiltering || this.open.Contains(section.Domain.Id);
        }

        this.isArranging = false;
    }

    private void OnKnowledgeChanged(object? sender, EventArgs args) => this.Refresh();

    private void OnConsolesPropertyChanged(object? sender, PropertyChangedEventArgs args)
    {
        if (args.PropertyName is nameof(EngineConsoles.Current))
        {
            this.Refresh();
            this.OnPropertyChanged(nameof(this.ResetQuestion));
        }
    }

    private void Refresh()
    {
        this.UpdateCards();
        var search = this.Search.Trim();
        var matches = this.cards.Values.Where(card => (!this.OnlyChanged || card.IsChanged) && card.Matches(search)).ToArray();
        this.ShowSections(matches);
        this.Notice = matches.Length > 0 ? null : this.NoticeFor(search);
    }

    // A card lives as long as its variable, so that the control that shows it stays while its value changes.
    private void UpdateCards()
    {
        var console = this.Consoles.Current;
        var variables = console.Catalog.Variables;
        if (!ReferenceEquals(console, this.shown))
        {
            this.shown = console;
            this.cards.Clear();
        }

        foreach (var gone in this.cards.Keys.Where(name => !variables.ContainsKey(name)).ToArray())
        {
            _ = this.cards.Remove(gone);
        }

        var changed = this.Consoles.ChangedIn(this.Consoles.Target).Select(static variable => variable.Name).ToHashSet(StringComparer.Ordinal);
        foreach (var variable in variables.Values)
        {
            if (this.cards.TryGetValue(variable.Name, out var card))
            {
                card.Update(variable, changed.Contains(variable.Name));
            }
            else
            {
                this.cards.Add(variable.Name, new(variable, changed.Contains(variable.Name), console.SetAsync));
            }
        }

        this.ChangedCount = changed.Count;
    }

    // While somebody looks for something, every section with a match is open; afterwards each is as it was.
    private void ShowSections(IEnumerable<EngineVariableCard> matches)
    {
        var domains = matches
            .GroupBy(static card => EngineDomain.Of(card.Variable.Name))
            .OrderBy(static group => group.Key.Order)
            .ThenBy(static group => group.Key.Id, StringComparer.Ordinal)
            .ToArray();
        this.isArranging = true;
        foreach (var gone in this.Sections.Where(section => !domains.Any(group => group.Key == section.Domain)).ToArray())
        {
            gone.PropertyChanged -= this.OnSectionPropertyChanged;
            _ = this.Sections.Remove(gone);
        }

        for (var index = 0; index < domains.Length; index++)
        {
            var domain = domains[index].Key;
            var isNew = index >= this.Sections.Count || this.Sections[index].Domain != domain;
            if (isNew)
            {
                var added = new EngineVariableSection(domain);
                added.PropertyChanged += this.OnSectionPropertyChanged;
                this.Sections.Insert(index, added);
            }

            var section = this.Sections[index];
            section.Show(domains[index]);
            if (isNew || this.wasFiltering != this.IsFiltering)
            {
                section.IsExpanded = this.IsFiltering || this.open.Contains(domain.Id);
            }
        }

        this.wasFiltering = this.IsFiltering;
        this.isArranging = false;
    }

    private void OnSectionPropertyChanged(object? sender, PropertyChangedEventArgs args)
    {
        if (this.isArranging || this.IsFiltering || sender is not EngineVariableSection section || args.PropertyName is not nameof(EngineVariableSection.IsExpanded))
        {
            return;
        }

        _ = section.IsExpanded ? this.open.Add(section.Domain.Id) : this.open.Remove(section.Domain.Id);
        this.Keep();
    }

    private EngineVariablesNotice? NoticeFor(string search)
    {
        if (!this.shown.IsAvailable)
        {
            return this.Consoles.Target == EngineTarget.Game
                ? new("The game has ended.", string.Empty, string.Empty, Action: null)
                : new("The editor's engine is not running.", "Its variables are here again when it runs.", "Start engine", this.StartEngineCommand);
        }

        // The engine has not told its variables yet, which takes a frame.
        return this.cards.Count == 0
            ? null
            : this.OnlyChanged && search.Length == 0
                ? new("Every variable has its default.", string.Empty, "Show all", this.ShowAllCommand)
                : new("No variable matches.", string.Empty, "Clear the filters", this.ShowAllCommand);
    }

    /// <summary>The stored state of the window.</summary>
    /// <param name="OnlyChanged">Whether only the changed variables show.</param>
    /// <param name="OpenDomains">The domains whose sections are open while nothing is searched.</param>
    internal sealed record Preferences(bool OnlyChanged, IReadOnlyList<string> OpenDomains);
}
