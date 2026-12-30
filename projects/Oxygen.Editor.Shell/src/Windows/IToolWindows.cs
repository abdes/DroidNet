// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.UI;
using Microsoft.UI.Xaml;

namespace Oxygen.Editor.Shell.Windows;

/// <summary>
/// Shows tools beside the windows of a project session. A tool window belongs to the window it was opened from: it stays
/// above it, can be moved to another display, and is minimized and closed with it.
/// </summary>
/// <remarks>It is used on the UI thread.</remarks>
public interface IToolWindows
{
    /// <summary>Brings the tool window of a kind to the front, and opens it first when its owner has none.</summary>
    /// <typeparam name="TView">The type of what the window shows.</typeparam>
    /// <param name="kind">The kind.</param>
    /// <param name="owner">The window it belongs to.</param>
    /// <param name="createView">Creates what a new window shows. The view is disposed with its window, if it can be.</param>
    /// <returns>What the window shows, or <see langword="null"/> when the owner is closed.</returns>
    public Task<TView?> ShowAsync<TView>(ToolWindowKind kind, WindowId owner, Func<TView> createView)
        where TView : UIElement;
}
