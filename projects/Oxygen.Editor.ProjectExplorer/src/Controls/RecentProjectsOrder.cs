// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.ProjectExplorer.Controls;

/// <summary>What orders the list of recent projects.</summary>
internal enum RecentProjectsOrder
{
    /// <summary>When each project was last used.</summary>
    LastUsed,

    /// <summary>The name of each project.</summary>
    Name,
}
