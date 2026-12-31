// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Reactive.Linq;
using DroidNet.Aura.Documents;
using DroidNet.Aura.Windowing;
using DroidNet.Coordinates;
using DroidNet.Documents;
using DroidNet.Routing;
using DroidNet.Routing.Events;
using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;
using Microsoft.UI;
using Microsoft.UI.Xaml;
using Oxygen.Editor.Shell.Documents;
using Windows.Graphics;

namespace Oxygen.Editor.DocumentWindows;

/// <summary>
///     Opens document windows: that of a tab torn out of one of the session's windows, at the point where the tab was
///     dropped, and one that was open before, where it was. Whoever opens it attaches the documents to it.
/// </summary>
/// <param name="router">The application's router, which opens the window on its page.</param>
/// <param name="windows">The window manager, which moves the window.</param>
/// <param name="loggerFactory">Optional factory of the service's logger.</param>
internal sealed partial class DocumentWindowFactory(IRouter router, IWindowManagerService windows, ILoggerFactory? loggerFactory = null) : IDocumentWindowFactory, IDocumentWindows
{
    private readonly ILogger logger = loggerFactory?.CreateLogger<DocumentWindowFactory>() ?? NullLogger<DocumentWindowFactory>.Instance;

    /// <inheritdoc />
    public async Task<WindowId?> CreateWindowAsync(IDocumentMetadata document, SpatialPoint<PhysicalScreenSpace> position)
    {
        ArgumentNullException.ThrowIfNull(document);

        if (await this.OpenAsync().ConfigureAwait(true) is not { } id)
        {
            this.LogNotOpened(document.Title);
            return null;
        }

        await windows.MoveWindowAsync(id, new PointInt32((int)Math.Round(position.Point.X), (int)Math.Round(position.Point.Y))).ConfigureAwait(true);
        this.LogOpened(document.Title, id);
        return id;
    }

    /// <inheritdoc />
    public async Task<WindowId?> OpenAsync(string placement)
    {
        ArgumentNullException.ThrowIfNull(placement);

        // Aura tells of a window before it shows, so nobody sees it in another place first.
        var placing = Task.CompletedTask;
        using (windows.WindowEvents
            .Where(static change => change.EventType == WindowLifecycleEventType.Created && change.Context.Category == EditorWindows.Document.Category)
            .Take(1)
            .Subscribe(change => placing = windows.RestoreWindowPlacementAsync(change.Context.Id, placement)))
        {
            var id = await this.OpenAsync().ConfigureAwait(true);
            await placing.ConfigureAwait(true);
            return id;
        }
    }

    private async Task<WindowId?> OpenAsync()
    {
        var navigation = EditorWindows.Document.CreateNavigation();
        Window? opened = null;
        using (router.Events.OfType<ActivationComplete>()
            .Where(activation => ReferenceEquals(activation.Options, navigation))
            .Subscribe(activation => opened = activation.Context.NavigationTarget as Window))
        {
            return await EditorWindows.OpenAsync(router, EditorWindows.Document, navigation).ConfigureAwait(true) ? opened?.AppWindow.Id : null;
        }
    }
}
