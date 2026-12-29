// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using DroidNet.Aura.Windowing;
using Microsoft.UI;

namespace DroidNet.Samples.Aura.MultiWindow;

/// <summary>
///     A tool of the sample, which changes the window it belongs to while both are in use.
/// </summary>
/// <param name="tools">Opens another tool.</param>
/// <param name="window">The tool's window.</param>
/// <param name="owner">The window it belongs to.</param>
[System.Diagnostics.CodeAnalysis.SuppressMessage("Maintainability", "CA1515:Consider making public types internal", Justification = "ViewModel classes must be public")]
public sealed partial class ToolViewModel(DemoToolWindows tools, WindowId window, IManagedWindow owner) : ObservableObject
{
    /// <summary>Gets the title of the window it belongs to.</summary>
    public string OwnerTitle { get; } = owner.Window.Title;

    /// <summary>Gets or sets how opaque the content of the owner is, in percent.</summary>
    public double OwnerOpacity
    {
        get => (owner.Window.Content?.Opacity ?? 1) * 100;
        set
        {
            if (owner.Window.Content is { } content)
            {
                content.Opacity = value / 100;
            }
        }
    }

    /// <summary>Gets or sets a value indicating whether the tool stays open, and its owner with it.</summary>
    [ObservableProperty]
    public partial bool RefusesToClose { get; set; }

    [RelayCommand]
    private Task OpenToolAsync() => tools.OpenAsync(window);
}
