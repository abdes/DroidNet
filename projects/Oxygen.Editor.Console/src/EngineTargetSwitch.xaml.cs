// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.ComponentModel;
using DroidNet.Controls;
using Microsoft.UI.Xaml.Controls;
using Oxygen.Editor.LivePreview.Consoles;

namespace Oxygen.Editor.Console;

/// <summary>Chooses which engine lines go to, while a game runs.</summary>
internal sealed partial class EngineTargetSwitch : UserControl
{
    /// <summary>Initializes a new instance of the <see cref="EngineTargetSwitch"/> class.</summary>
    /// <param name="consoles">The consoles of the session's engines.</param>
    public EngineTargetSwitch(EngineConsoles consoles)
    {
        this.Consoles = consoles;
        this.InitializeComponent();

        // Bindings wait for the control to load, and by then it has taken its room, game or not.
        this.Bindings.Update();
        this.WhileLoaded(
            () =>
            {
                this.Consoles.PropertyChanged += this.OnConsolesPropertyChanged;
                this.ShowTarget();
            },
            () => this.Consoles.PropertyChanged -= this.OnConsolesPropertyChanged);
    }

    /// <summary>Gets the consoles of the session's engines.</summary>
    public EngineConsoles Consoles { get; }

    private void ShowTarget() => this.Targets.SelectedIndex = (int)this.Consoles.Target;

    private void OnConsolesPropertyChanged(object? sender, PropertyChangedEventArgs args)
    {
        if (args.PropertyName is nameof(EngineConsoles.Target))
        {
            this.ShowTarget();
        }
    }

    // While the control loads, nothing is selected yet.
    private void OnSelectionChanged(object sender, SelectionChangedEventArgs args)
    {
        if (this.IsLoaded && this.Targets.SelectedIndex >= 0)
        {
            this.Consoles.Target = (EngineTarget)this.Targets.SelectedIndex;
        }
    }
}
