// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Editor.Scripting;

namespace Oxygen.Editor.Workspace;

/// <content>Starts the project's script and input tooling when the workspace opens.</content>
public partial class WorkspaceViewModel
{
    private ProjectScriptTooling? scriptTooling;

    private void OnScriptingNavigated()
    {
        if (this.session?.Context is { } project && this.scriptTooling is { } tooling)
        {
            _ = Task.Run(() => tooling.Ensure(project));
        }
    }
}
