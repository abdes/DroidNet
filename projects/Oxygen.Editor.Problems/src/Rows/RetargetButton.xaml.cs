// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Oxygen.Editor.Pickers;

namespace Oxygen.Editor.Problems.Rows;

/// <summary>A button that picks the asset references should name, over their <see cref="ReferenceRetarget"/>.</summary>
public sealed partial class RetargetButton : UserControl
{
    /// <summary>Identifies the <see cref="Retarget"/> property.</summary>
    public static readonly DependencyProperty RetargetProperty = DependencyProperty.Register(nameof(Retarget), typeof(ReferenceRetarget), typeof(RetargetButton), new PropertyMetadata(defaultValue: null));

    /// <summary>Initializes a new instance of the <see cref="RetargetButton"/> class.</summary>
    public RetargetButton()
    {
        this.InitializeComponent();
    }

    /// <summary>Gets or sets what rewrites the references.</summary>
    public ReferenceRetarget? Retarget { get => (ReferenceRetarget?)this.GetValue(RetargetProperty); set => this.SetValue(RetargetProperty, value); }

    // The choices are filled before the flyout opens, since a picker refuses a change of its lists while they attach.
    private void OnClick(object sender, RoutedEventArgs args)
    {
        this.Retarget?.Begin();
        this.PickerFlyout.ShowAt(this.PickButton);
    }

    private void OnClosed(object? sender, object args) => this.Retarget?.End();

    private async void OnChoiceInvoked(object? sender, AssetChoice choice)
    {
        this.PickerFlyout.Hide();
        if (this.Retarget is { } retarget && choice.Asset is { } asset)
        {
            await retarget.ApplyAsync(asset).ConfigureAwait(true);
        }
    }
}
