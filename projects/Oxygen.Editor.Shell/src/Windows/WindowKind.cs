// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Aura;
using DroidNet.Aura.Decoration;
using DroidNet.Routing;

namespace Oxygen.Editor.Shell.Windows;

/// <summary>A kind of window of the editor: what tells it from the others, and what each window of it is made with.</summary>
/// <param name="Name">The name of the target that opens a window of this kind.</param>
/// <param name="Category">The category by which Aura knows the windows of this kind.</param>
/// <param name="Page">The URL of the page that a new window shows.</param>
public sealed record WindowKind(string Name, WindowCategory Category, string Page)
{
    /// <summary>
    /// Gets the style, with the menu, or <see langword="null"/> for the one that Aura has for the category. What the user's settings
    /// say about the category comes first.
    /// </summary>
    public WindowDecorationOptions? Style { get; init; }

    /// <summary>Gets for whom the position is kept from one window of this kind to the next.</summary>
    public WindowPositionOwner Position { get; init; }

    /// <summary>Creates the options of a navigation that opens a window of this kind.</summary>
    /// <param name="replaces">Whether the window that is active closes then.</param>
    /// <returns>The options. They belong to one navigation, whose events have them.</returns>
    public FullNavigation CreateNavigation(bool replaces = false)
        => new() { Target = new Target { Name = this.Name }, ReplaceTarget = replaces };
}
