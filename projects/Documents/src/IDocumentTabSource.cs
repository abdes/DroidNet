// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.UI;

namespace DroidNet.Documents;

/// <summary>
///     Application-facing contract that feeds the document tabs of each window. The app implements it and raises
///     events using <see cref="IDocumentMetadata"/>. Aura (the UI layer) subscribes to the events
///     to drive the TabStrip UI and maintain window document lists, and follows each open tab's
///     <see cref="System.ComponentModel.INotifyPropertyChanged.PropertyChanged"/> for its title,
///     icon and dirty state.
/// </summary>
/// <remarks>
///     <para><b>Threading and event contract:</b></para>
///     <list type="bullet">
///       <item>
///         Implementations may raise events from any thread. UI subscribers must marshal to the UI
///         thread (for example using <c>DispatcherQueue.TryEnqueue</c>) before touching UI
///         controls.</item>
///       <item>
///         The <see cref="DocumentClosing"/> event is a pre-close notification. Handlers may
///         register async veto tasks via <see
///         cref="DocumentClosingEventArgs.AddVetoTask(Task{bool})"/>. The service implementation
///         should await all veto tasks and cancel the close if any veto returns <see
///         langword="false"/>.</item>
///       <item>
///         When the UI raises a close for a tab (TabStrip.TabCloseRequested), the UI should call
///         <see cref="CloseDocumentAsync(WindowId,DocumentId,bool)"/>. Aura does not attempt to close
///         windows - app is responsible for deciding and implementing the policy to close windows
///         or detach documents as needed.</item>
///     </list>
/// </remarks>
public interface IDocumentTabSource
{
    /// <summary>
    ///     Raised when a document is opened on a window.
    /// </summary>
    public event EventHandler<DocumentOpenedEventArgs>? DocumentOpened;

    /// <summary>
    ///     Raised to allow application handlers to register async veto tasks before a document
    ///     close. Subscribers should use <see
    ///     cref="DocumentClosingEventArgs.AddVetoTask(Task{bool})"/> if they need to perform
    ///     asynchronous checks that could veto the close.
    /// </summary>
    public event EventHandler<DocumentClosingEventArgs>? DocumentClosing;

    /// <summary>
    ///     Raised after a document closed successfully.
    /// </summary>
    public event EventHandler<DocumentClosedEventArgs>? DocumentClosed;

    /// <summary>
    ///     Raised when a document is detached from a window (e.g., tear-out started).
    /// </summary>
    public event EventHandler<DocumentDetachedEventArgs>? DocumentDetached;

    /// <summary>
    ///     Raised when a document is attached to a window (e.g., on drop from tear-out).
    /// </summary>
    public event EventHandler<DocumentAttachedEventArgs>? DocumentAttached;

    /// <summary>
    ///     Raised when the app activated a document in a window (selection).
    /// </summary>
    public event EventHandler<DocumentActivatedEventArgs>? DocumentActivated;

    /// <summary>
    ///     Opens a document's tab on the specified window. The tab's key is
    ///     <see cref="IDocumentMetadata.DocumentId"/>.
    /// </summary>
    /// <param name="windowId">The ID of the window to add the document to.</param>
    /// <param name="metadata">The document metadata supplied by the application.</param>
    /// <param name="indexHint">Preferred insertion index; -1 to append.</param>
    /// <param name="shouldSelect">When true the document will be selected after open.</param>
    /// <returns><see langword="true"/> when the tab opened; <see langword="false"/> when the service refused it.</returns>
    public Task<bool> OpenDocumentAsync(WindowId windowId, IDocumentMetadata metadata, int indexHint = -1, bool shouldSelect = true);

    /// <summary>
    ///     Requests close of the specified document. Returns true when the document
    ///     was successfully closed; false if the operation was vetoed by the app.
    /// </summary>
    /// <param name="windowId">The ID of the window that initiated the close request.</param>
    /// <param name="documentId">The document identifier.</param>
    /// <param name="force">When true, bypasses app-level checks and forces closure.</param>
    /// <returns>True when the document closed; false if the app vetoed the close.</returns>
    public Task<bool> CloseDocumentAsync(WindowId windowId, DocumentId documentId, bool force = false);

    /// <summary>
    ///     Detaches a document from its host window as part of a tear-out flow.
    ///     Returns the document metadata when the detach succeeds. A <see langword="null"/> result
    ///     means the service refused: it raises no event, and the tab stays where it is.
    /// </summary>
    /// <param name="windowId">The ID of the window from which the document is being detached.</param>
    /// <param name="documentId">The document identifier to detach.</param>
    /// <returns>The document metadata when detached, or <see langword="null"/> when refused.</returns>
    public Task<IDocumentMetadata?> DetachDocumentAsync(WindowId windowId, DocumentId documentId);

    /// <summary>
    ///     Attaches an app-provided document to a target window.
    /// </summary>
    /// <param name="targetWindowId">The ID of the window to attach the document to.</param>
    /// <param name="metadata">The provided document metadata.</param>
    /// <param name="indexHint">Preferred insertion index; -1 to append.</param>
    /// <param name="shouldSelect">When true the document will be selected after attach.</param>
    /// <returns>True when the operation succeeded.</returns>
    public Task<bool> AttachDocumentAsync(WindowId targetWindowId, IDocumentMetadata metadata, int indexHint = -1, bool shouldSelect = true);

    /// <summary>
    ///     Requests activation (selection) of the document in the specified window.
    /// </summary>
    /// <param name="windowId">The ID of the window that should host the document selection.</param>
    /// <param name="documentId">The id of the document to select.</param>
    /// <returns>True when the selection was successful.</returns>
    public Task<bool> SelectDocumentAsync(WindowId windowId, DocumentId documentId);

    /// <summary>
    ///     Notes that the user moved a document's tab to another place in its window, where the tab already is.
    /// </summary>
    /// <param name="windowId">The ID of the window that has the tab.</param>
    /// <param name="documentId">The document whose tab was moved.</param>
    /// <param name="index">The place of the tab among all tabs of the window.</param>
    public void MoveDocument(WindowId windowId, DocumentId documentId, int index);

    /// <summary>
    ///     Gets a list of all open documents for the specified window, in the order of their tabs.
    /// </summary>
    /// <param name="windowId">The ID of the window to get documents for.</param>
    /// <returns>A read-only list of document metadata.</returns>
    public IReadOnlyList<IDocumentMetadata> GetOpenDocuments(WindowId windowId);

    /// <summary>
    ///     Gets the ID of the currently active document for the specified window.
    /// </summary>
    /// <param name="windowId">The ID of the window to get the active document for.</param>
    /// <returns>The ID of the active document, or null if no document is active.</returns>
    public DocumentId? GetActiveDocumentId(WindowId windowId);
}
