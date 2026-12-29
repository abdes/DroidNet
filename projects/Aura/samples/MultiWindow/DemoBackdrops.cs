// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics.CodeAnalysis;
using System.Reactive.Linq;
using CommunityToolkit.Mvvm.ComponentModel;
using DroidNet.Aura.Decoration;
using DroidNet.Aura.Settings;
using DroidNet.Aura.Windowing;
using DroidNet.Config;

namespace DroidNet.Samples.Aura.MultiWindow;

/// <summary>
///     The backdrop that the user chose for every window of the sample, from the page or from the menu. The first choice
///     gives each window that of its category.
/// </summary>
[SuppressMessage("Maintainability", "CA1515:Consider making public types internal", Justification = "The sample's view models take it")]
public sealed partial class DemoBackdrops : ObservableObject, IDisposable
{
    private readonly IWindowManagerService windows;
    private readonly ISettingsService<IWindowDecorationSettings> decorations;
    private readonly IDisposable newWindows;

    /// <summary>
    ///     Initializes a new instance of the <see cref="DemoBackdrops"/> class.
    /// </summary>
    /// <param name="windows">The window manager, which knows the open windows.</param>
    /// <param name="decorations">The decoration of each category.</param>
    public DemoBackdrops(IWindowManagerService windows, ISettingsService<IWindowDecorationSettings> decorations)
    {
        ArgumentNullException.ThrowIfNull(windows);
        this.windows = windows;
        this.decorations = decorations;
        this.newWindows = windows.WindowEvents
            .Where(static evt => evt.EventType == WindowLifecycleEventType.Created)
            .Subscribe(evt => this.ApplyTo(evt.Context));
    }

    /// <summary>Gets the choices, that of the category first.</summary>
    public static IReadOnlyList<BackdropChoice> Available { get; } =
    [
        new("That of its category", Backdrop: null),
        .. Enum.GetValues<BackdropKind>().Select(static backdrop => new BackdropChoice(backdrop.ToString(), backdrop)),
    ];

    /// <summary>Gets or sets the choice for every window.</summary>
    [ObservableProperty]
    public partial BackdropChoice Selected { get; set; } = Available[0];

    /// <inheritdoc/>
    public void Dispose() => this.newWindows.Dispose();

    partial void OnSelectedChanged(BackdropChoice value)
    {
        foreach (var window in this.windows.OpenWindows)
        {
            this.ApplyTo(window);
        }
    }

    // Aura follows the decorations of an open window.
    private void ApplyTo(IManagedWindow window)
    {
        if (window is { Category: { } category, Decorations: { } current })
        {
            var backdrop = this.Selected.Backdrop ?? this.decorations.Settings.GetEffectiveDecoration(category).Backdrop;
            window.Decorations = current with { Backdrop = backdrop };
        }
    }
}
