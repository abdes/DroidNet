// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.Data.Kept;

/// <summary>A record that belongs to one project. It names the project, because a copy of a project has the same settings.</summary>
public interface IProjectRecord
{
    /// <summary>Gets the identity of the project that the record was written for.</summary>
    public Guid ProjectId { get; }
}
