// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.Data.Kept;

/// <summary>What went wrong with a kept record.</summary>
public enum KeptStateProblem
{
    /// <summary>The record could not be read.</summary>
    Unreadable,

    /// <summary>The record was read, and its owner cannot use it: it is of another version, or its values are invalid.</summary>
    Refused,

    /// <summary>The record could not be written. The next change writes it again.</summary>
    NotSaved,
}
