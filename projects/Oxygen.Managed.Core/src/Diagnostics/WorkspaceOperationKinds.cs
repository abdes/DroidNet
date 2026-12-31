// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Managed.Core.Diagnostics;

/// <summary>
/// Stable operation-kind identifiers for the windows and panels of a workspace.
/// </summary>
public static class WorkspaceOperationKinds
{
    /// <summary>
    /// Showing a panel in a window of its own.
    /// </summary>
    public const string FloatPanel = "Workspace.Panel.Float";

    /// <summary>
    /// Keeping the arrangement of the panels, and bringing it back.
    /// </summary>
    public const string KeepLayout = "Workspace.Layout.Keep";

    /// <summary>
    /// Keeping which documents are open, and opening them again.
    /// </summary>
    public const string KeepDocuments = "Workspace.Documents.Keep";
}
