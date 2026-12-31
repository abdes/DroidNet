// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Aura;
using DroidNet.Aura.Settings;
using DroidNet.Aura.Windowing;
using DroidNet.Config;
using DroidNet.Routing;
using DroidNet.Routing.WinUI;
using Microsoft.UI.Xaml;

namespace Oxygen.Editor.Shell.Windows;

/// <summary>Creates every window that the router opens, from its kind. Each navigation to a kind opens a new window.</summary>
public sealed class WindowKindFactory : IWindowSource
{
    private readonly Lazy<IWindowFactory> factory;
    private readonly Dictionary<string, WindowKind> kinds;

    /// <summary>Initializes a new instance of the <see cref="WindowKindFactory"/> class, and gives Aura the styles of the kinds.</summary>
    /// <param name="factory">Creates the windows. It is made for the first one, because it needs the router, which needs this.</param>
    /// <param name="styles">Aura's styles, which are used when it creates a window.</param>
    /// <param name="kinds">The kinds of windows, each with a name of its own.</param>
    public WindowKindFactory(Lazy<IWindowFactory> factory, ISettingsService<IWindowDecorationSettings> styles, IEnumerable<WindowKind> kinds)
    {
        ArgumentNullException.ThrowIfNull(styles);
        this.factory = factory;
        this.kinds = kinds.ToDictionary(static kind => kind.Name, StringComparer.Ordinal);
        foreach (var kind in this.kinds.Values)
        {
            if (kind.Style is { } style)
            {
                styles.Settings.SetApplicationDefault(kind.Category, style);
            }
        }
    }

    /// <inheritdoc/>
    /// <exception cref="ArgumentException">There is no kind of the target's name.</exception>
    public Window GetWindow(Target target)
    {
        ArgumentNullException.ThrowIfNull(target);

        // The router asks on the thread of the windows, where Aura creates one without waiting.
        return this.kinds.TryGetValue(target.Name, out var kind)
            ? this.factory.Value.CreateDecoratedWindow<RoutedWindow>(kind.Category).GetAwaiter().GetResult()
            : throw new ArgumentException($"there is no kind of window `{target.Name}`", nameof(target));
    }
}
