// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using Windows.System;

namespace Oxygen.Editor.Console.Variables;

/// <summary>The dialog of the engine's variables: search, what is changed, and a section of cards for each domain.</summary>
internal sealed partial class EngineVariablesView : UserControl, IDisposable
{
    /// <summary>Initializes a new instance of the <see cref="EngineVariablesView"/> class.</summary>
    /// <param name="viewModel">The variables, which this disposes.</param>
    public EngineVariablesView(EngineVariablesViewModel viewModel)
    {
        ArgumentNullException.ThrowIfNull(viewModel);
        this.ViewModel = viewModel;
        this.InitializeComponent();
        this.TargetSwitch.Content = new EngineTargetSwitch(viewModel.Consoles) { Margin = new Thickness(0, 8, 0, 0) };
    }

    /// <summary>Gets the variables.</summary>
    public EngineVariablesViewModel ViewModel { get; }

    /// <inheritdoc/>
    public void Dispose() => this.ViewModel.Dispose();

    private void OnResetAllClick(object sender, RoutedEventArgs args) => this.ResetFlyout.Hide();

    // A text counts when its box loses the cursor. Enter says that it is complete too.
    private void OnTextKeyDown(object sender, KeyRoutedEventArgs args)
    {
        if (args.Key == VirtualKey.Enter && sender is TextBox { DataContext: EngineVariableCard card } box)
        {
            card.Text = box.Text;
            args.Handled = true;
        }
    }
}
