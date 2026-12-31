// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using CommunityToolkit.WinUI;
using DroidNet.Aura.Windowing;
using Oxygen.Editor.Data.Kept;

namespace Oxygen.Editor.Shell.Windows;

/// <summary>Writes what the editor keeps before a window goes, and so before its project or the editor closes.</summary>
/// <param name="windows">The open windows.</param>
/// <param name="states">What the editor keeps.</param>
public sealed class KeptStatesClose(IWindowManagerService windows, KeptStates states) : IWindowCloseParticipant
{
    /// <inheritdoc/>
    public WindowCloseLevel Level => WindowCloseLevel.Window;

    /// <inheritdoc/>
    public Task<WindowCloseStep?> PrepareAsync(WindowClose close)
    {
        ArgumentNullException.ThrowIfNull(close);

        // The states are used on the thread of the windows, and a close ends on whichever thread it reached.
        return Task.FromResult<WindowCloseStep?>(windows.GetWindow(close.Window) is { } window
            ? new WindowCloseStep(finalize: () => window.DispatcherQueue.EnqueueAsync(states.FlushAsync))
            : WindowCloseStep.None);
    }
}
