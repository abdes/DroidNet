// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using CommunityToolkit.WinUI;
using Microsoft.UI;
using Microsoft.UI.Windowing;

namespace DroidNet.Aura.Windowing;

/// <content>
///     Closing. A window closes with the windows it owns, and only when every one of them agrees. This part asks them,
///     tells them the outcome, and makes sure that each one learns that it has closed. All of it happens on the thread of
///     the windows, whichever thread a handler continues on.
/// </content>
public sealed partial class WindowManagerService
{
    /// <inheritdoc />
    public async Task<bool> CloseWindowAsync(WindowId windowId)
    {
        ObjectDisposedException.ThrowIf(this.isDisposed, this);

        if (!this.windows.TryGetValue(windowId, out var context))
        {
            this.LogCloseMissingWindow(windowId);
            return false;
        }

        var closed = new TaskCompletionSource<bool>(TaskCreationOptions.RunContinuationsAsynchronously);
        return await this.dispatcherQueue.EnqueueAsync(() => this.TryCloseAsync(context, closed)).ConfigureAwait(false) && await closed.Task.ConfigureAwait(false);
    }

    /// <inheritdoc />
    public async Task CloseAllWindowsAsync()
    {
        ObjectDisposedException.ThrowIf(this.isDisposed, this);

        // An owned window closes with its owner.
        var windowIds = this.windows.Values.Where(static window => window.Owner is null).Select(static window => window.Id).ToList();
        this.LogClosingAllWindows(windowIds.Count);

        foreach (var windowId in windowIds)
        {
            _ = await this.CloseWindowAsync(windowId).ConfigureAwait(false);
        }
    }

    /// <summary>
    ///     Asks a window and the windows it owns to close, and closes them when all agree. It is called on the thread of
    ///     the windows.
    /// </summary>
    /// <param name="window">The window to close.</param>
    /// <param name="closed">Completed when the window has closed, for a caller that waits for it.</param>
    /// <returns><see langword="true"/> when the window closes; <see langword="false"/> when it stays open.</returns>
    private async Task<bool> TryCloseAsync(ManagedWindow window, TaskCompletionSource<bool>? closed = null)
    {
        IReadOnlyList<ManagedWindow> closing = [window, .. this.WindowsOwnedBy(window.Id)];
        if (!this.TryBeginClose(closing, closed))
        {
            this.LogCloseAlreadyInProgress(window.Id);
            return false;
        }

        try
        {
            if (!await this.ApproveCloseAsync(closing).ConfigureAwait(true))
            {
                this.LogCloseWindowCancelled(window.Id);
                this.EndClose(closing);
                return false;
            }

            if (this.pendingCloseOperations.TryGetValue(window.Id, out var operation))
            {
                operation.IsApproved = true;
            }

            // The windows it owns close as it closes (OnWindowClosed).
            window.Window.Close();
            return true;
        }
        catch
        {
            this.EndClose(closing);
            throw;
        }
    }

    // Marks every window as closing, or none of them when one already is.
    private bool TryBeginClose(IReadOnlyList<ManagedWindow> closing, TaskCompletionSource<bool>? closed)
    {
        for (var index = 0; index < closing.Count; index++)
        {
            if (!this.pendingCloseOperations.TryAdd(closing[index].Id, new CloseOperation(index == 0 ? closed : null)))
            {
                this.EndClose(closing.Take(index));
                return false;
            }
        }

        return true;
    }

    private void EndClose(IEnumerable<ManagedWindow> closing)
    {
        foreach (var window in closing)
        {
            _ = this.pendingCloseOperations.TryRemove(window.Id, out _);
        }
    }

    // Asks each window in turn, until one refuses, and then tells every one that was asked what came of it.
    private async Task<bool> ApproveCloseAsync(IReadOnlyList<ManagedWindow> closing)
    {
        var asked = new List<WindowClosingEventArgs>(closing.Count);
        var approved = true;
        try
        {
            foreach (var window in closing)
            {
                var args = new WindowClosingEventArgs { WindowId = window.Id };
                asked.Add(args);
                await this.RaiseWindowClosingAsync(args).ConfigureAwait(true);
                if (args.Cancel)
                {
                    approved = false;
                    break;
                }
            }
        }
        catch
        {
            foreach (var args in asked)
            {
                await args.CompleteAsync(approved: false).ConfigureAwait(true);
            }

            throw;
        }

        // The first window is told last: what it releases, the windows it owns may still need.
        foreach (var args in asked.AsEnumerable().Reverse())
        {
            await args.CompleteAsync(approved).ConfigureAwait(true);
            approved &= !args.Cancel;
        }

        return approved;
    }

    // Every handler is asked, also after one refused, and none of them can take back a refusal.
    private async Task RaiseWindowClosingAsync(WindowClosingEventArgs args)
    {
        if (this.WindowClosing is not { } handlers)
        {
            return;
        }

        var refused = false;
        foreach (var handler in handlers.GetInvocationList().Cast<AsyncEventHandler<WindowClosingEventArgs>>())
        {
            await handler(this, args).ConfigureAwait(true);
            refused |= args.Cancel;
            args.Cancel = refused;
        }
    }

    // The user closes a window, with its button or the system's commands. Windows waits for no answer, so the request
    // is always refused, and the window closes once everybody has agreed.
    private async void OnCloseRequested(ManagedWindow window, AppWindowClosingEventArgs args)
    {
        this.LogClosingWindow(window.Id);
        if (this.pendingCloseOperations.TryGetValue(window.Id, out var operation) && operation.IsApproved)
        {
            return;
        }

        args.Cancel = true;
        _ = await this.TryCloseAsync(window).ConfigureAwait(true);
    }

    private void OnWindowClosed(WindowId windowId)
    {
        // Windows destroys the windows that this one owns without telling them. They close here, while they still can.
        foreach (var owned in this.WindowsOwnedBy(windowId))
        {
            owned.Window.Close();
        }

        if (!this.windows.TryRemove(windowId, out var context))
        {
            return;
        }

        this.LogWindowClosed(context.Id);

        context.Cleanup?.Invoke();

        this.windowEventsSubject.OnNext(WindowLifecycleEvent.Create(WindowLifecycleEventType.Closed, context));

        if (this.activeWindow?.Id == windowId)
        {
            this.activeWindow = null;
        }

        if (this.pendingCloseOperations.TryRemove(windowId, out var operation))
        {
            _ = operation.Closed?.TrySetResult(true);
        }

        _ = this.WindowClosed?.Invoke(this, new WindowClosedEventArgs { WindowId = windowId });
    }

    /// <summary>The close of one window, from the request until it has closed or stays open.</summary>
    /// <param name="closed">Completed when the window has closed; <see langword="null"/> when nobody waits for it.</param>
    private sealed class CloseOperation(TaskCompletionSource<bool>? closed)
    {
        public TaskCompletionSource<bool>? Closed { get; } = closed;

        /// <summary>Gets or sets a value indicating whether everybody has agreed, so that the window may close at once.</summary>
        public bool IsApproved { get; set; }
    }
}
