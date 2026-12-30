// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using Oxygen.Editor.LivePreview.Consoles;

namespace Oxygen.Editor.Viewports;

/// <summary>
/// The way from an editor's viewports to the variables of the engine that draws them, and the note that some are changed: a
/// picture that somebody has changed last week looks like a fault of the scene.
/// </summary>
public sealed partial class EngineVariablesAccess : ObservableObject, IDisposable
{
    private readonly EngineConsoles consoles;
    private readonly Func<bool, Task> show;

    /// <summary>Initializes a new instance of the <see cref="EngineVariablesAccess"/> class.</summary>
    /// <param name="consoles">The consoles of the session's engines.</param>
    /// <param name="show">Shows the variables in the editor's window: only the changed ones, or as they were left.</param>
    public EngineVariablesAccess(EngineConsoles consoles, Func<bool, Task> show)
    {
        ArgumentNullException.ThrowIfNull(consoles);
        ArgumentNullException.ThrowIfNull(show);
        this.consoles = consoles;
        this.show = show;
        consoles.KnowledgeChanged += this.OnKnowledgeChanged;
        this.Count();
    }

    /// <summary>Gets what the note says: how many variables are changed.</summary>
    public string Note => this.ChangedCount == 1 ? "1 engine variable changed" : $"{this.ChangedCount} engine variables changed";

    /// <summary>Gets a value indicating whether there is something to say.</summary>
    public bool HasNote => this.ChangedCount > 0;

    [ObservableProperty]
    [NotifyPropertyChangedFor(nameof(Note))]
    [NotifyPropertyChangedFor(nameof(HasNote))]
    private partial int ChangedCount { get; set; }

    /// <inheritdoc/>
    public void Dispose() => this.consoles.KnowledgeChanged -= this.OnKnowledgeChanged;

    [RelayCommand]
    private Task ShowAsync() => this.show(false);

    [RelayCommand]
    private Task ShowChangedAsync() => this.show(true);

    private void OnKnowledgeChanged(object? sender, EventArgs args) => this.Count();

    private void Count() => this.ChangedCount = this.consoles.ChangedIn(EngineTarget.Editor).Count;
}
