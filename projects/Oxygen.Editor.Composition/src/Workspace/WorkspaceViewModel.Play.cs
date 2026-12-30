// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Editor.LivePreview.Play;

namespace Oxygen.Editor.Workspace;

/// <content>Quits the player when the workspace closes.</content>
public partial class WorkspaceViewModel
{
    [System.Diagnostics.CodeAnalysis.SuppressMessage("Usage", "CA2213:Disposable fields should be disposed", Justification = "A singleton of the workspace window's scope, which disposes it.")]
    private PlaySession? playSession;

    // The player is quit with the project; the connection's end would quit it too.
    private void ShutdownPlayServices()
    {
        if (this.playSession is { } session)
        {
            this.playSession = null;
            _ = session.ShutdownAsync();
        }
    }
}
