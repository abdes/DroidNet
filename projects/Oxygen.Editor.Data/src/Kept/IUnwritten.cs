// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.Data.Kept;

/// <summary>A record with a change that is not written yet.</summary>
internal interface IUnwritten
{
    /// <summary>Writes the change now.</summary>
    /// <returns>A task that completes when it is written, or has failed.</returns>
    public Task FlushAsync();
}
