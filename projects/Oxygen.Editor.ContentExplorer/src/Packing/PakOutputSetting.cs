// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Editor.Data.Kept;

namespace Oxygen.Editor.ContentExplorer.Packing;

/// <summary>The output of a project's pak on this machine, which Build pak remembers.</summary>
public sealed record PakOutputSetting : IProjectRecord
{
    /// <summary>Gets the project the output belongs to; a path can be reused by another project.</summary>
    public Guid ProjectId { get; init; }

    /// <summary>Gets the pak's absolute path.</summary>
    public string Path { get; init; } = string.Empty;
}
