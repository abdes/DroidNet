// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Reactive.Linq;
using DroidNet.Aura;
using DroidNet.Aura.Decoration;
using DroidNet.Aura.Windowing;
using DroidNet.Routing;
using DroidNet.Routing.Events;
using Microsoft.UI;
using Oxygen.Editor.Projects;
using Oxygen.Editor.Shell.Menus;
using Oxygen.Editor.Shell.Windows;

namespace Oxygen.Editor;

/// <summary>
///     The editor's top-level windows: the kinds that the application's router opens, which are the Start window, a project's
///     workspace window and the document windows its tabs are torn out into; and how Aura's window manager tells their session.
/// </summary>
/// <remarks>
///     Aura's window manager is the editor's window registry: a window's kind is its <see cref="WindowCategory" />, and a
///     window of a project session carries the session in its metadata.
/// </remarks>
public static class EditorWindows
{
    /// <summary>The metadata key under which a window of a project session holds its <see cref="IProjectSession" />.</summary>
    public const string SessionMetadataKey = "Oxygen.ProjectSession";

    /// <summary>Gets the Start window, which shows the Project Explorer. It opens where the user left it.</summary>
    public static WindowKind Start { get; } = new("wnd-pe", new WindowCategory("wnd-pe"), "/pe/home") { Position = WindowPositionOwner.User };

    /// <summary>
    ///     Gets a project's workspace window. It has document tabs in the title bar and the main menu behind a button, and opens
    ///     where that of the same project was.
    /// </summary>
    public static WindowKind Workspace { get; } = new("wnd-we", new WindowCategory("wnd-we"), "/we")
    {
        Style = WindowDecorationBuilder.ForMainWindow()
            .WithTitleBar(TitleBarOptions.Default with { WithDocumentTabs = true })
            .WithMenu(MainMenuProvider.Id, isCompact: true)
            .Build(),
        Position = WindowPositionOwner.Project,
    };

    /// <summary>
    ///     Gets a document window, which a tab torn out of another window of the session opens where it is dropped. It is one of
    ///     Aura's document windows, which show document tabs.
    /// </summary>
    public static WindowKind Document { get; } = new("wnd-doc", WindowCategory.Document, "/doc");

    /// <summary>Gets every kind of window that the application's router opens.</summary>
    public static IReadOnlyList<WindowKind> Kinds { get; } = [Start, Workspace, Document];

    /// <summary>Gets the open windows of a project session, as Aura's window manager knows them.</summary>
    /// <param name="windows">The window manager.</param>
    /// <param name="session">The session.</param>
    /// <returns>The session's windows.</returns>
    public static IReadOnlyList<IManagedWindow> WindowsOf(IWindowManagerService windows, IProjectSession session)
    {
        ArgumentNullException.ThrowIfNull(windows);
        return [.. windows.OpenWindows.Where(window => window.Metadata is { } metadata
            && metadata.TryGetValue(SessionMetadataKey, out var owner) && ReferenceEquals(owner, session))];
    }

    /// <summary>Tells whether a window is the last workspace window of a project session.</summary>
    /// <param name="windows">The window manager.</param>
    /// <param name="session">The session.</param>
    /// <param name="window">The window that closes.</param>
    /// <returns><see langword="true" /> when no other workspace window of the session is open.</returns>
    public static bool IsLastWorkspaceWindow(IWindowManagerService windows, IProjectSession session, WindowId window)
    {
        var workspaces = WindowsOf(windows, session).Where(static managed => managed.Category == Workspace.Category).ToList();
        return workspaces.Count == 1 && workspaces[0].Id == window;
    }

    /// <summary>Opens a window of a kind on its page, and reports whether the navigation succeeded.</summary>
    /// <param name="router">The application's router.</param>
    /// <param name="kind">The kind of window.</param>
    /// <param name="navigation">The navigation's options, which identify its events (<see cref="WindowKind.CreateNavigation"/>).</param>
    /// <returns><see langword="false" /> when the router reported a failure of this navigation.</returns>
    /// <remarks>The router reports a failed navigation as an event, not as an exception: this watches its own.</remarks>
    public static async Task<bool> OpenAsync(IRouter router, WindowKind kind, FullNavigation navigation)
    {
        ArgumentNullException.ThrowIfNull(router);
        ArgumentNullException.ThrowIfNull(kind);
        var failed = false;
        using var failures = router.Events.OfType<NavigationError>()
            .Where(error => ReferenceEquals(error.Options, navigation))
            .Subscribe(_ => failed = true);
        await router.NavigateAsync(kind.Page, navigation).ConfigureAwait(true);
        return !failed;
    }
}
