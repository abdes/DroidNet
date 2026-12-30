// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.Data.Kept;

/// <summary>What the owner of a kept record decides about it.</summary>
/// <typeparam name="T">The record.</typeparam>
public sealed record KeptStateOptions<T>
    where T : class
{
    /// <summary>Gets what tells whether a stored record can be used, such as its version and its ranges. By default every one can.</summary>
    public Func<T, bool>? IsUsable { get; init; }

    /// <summary>
    /// Gets what makes one record of the stored one and of a change made while it was read, in this order. By default the change
    /// replaces the stored record.
    /// </summary>
    public Func<T, T, T>? Merge { get; init; }

    /// <summary>Gets what tells people about a failure. By default it is logged.</summary>
    public Action<KeptStateFailure>? Failed { get; init; }
}
