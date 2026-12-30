// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Editor.Data.Kept;
using Oxygen.Editor.Data.Settings;

namespace Oxygen.Editor.Shell.Windows;

/// <summary>Where the tool windows were when they were closed, for each kind. It is kept with the editor's settings.</summary>
/// <param name="states">Keeps the record from one start to the next.</param>
public sealed class ToolWindowPlacements(KeptStates states)
{
    /// <summary>Gets where the last window of a kind was.</summary>
    /// <param name="kind">The kind.</param>
    /// <returns>The place, as Aura describes it, or <see langword="null"/> when none is kept.</returns>
    public Task<string?> LoadAsync(ToolWindowKind kind)
    {
        ArgumentNullException.ThrowIfNull(kind);
        return states.ForUser(KeyOf(kind)).LoadAsync();
    }

    /// <summary>Keeps where a window of a kind is.</summary>
    /// <param name="kind">The kind.</param>
    /// <param name="placement">The place, as Aura describes it.</param>
    /// <returns>A task that completes when it is kept. It never fails.</returns>
    public Task SaveAsync(ToolWindowKind kind, string placement)
    {
        ArgumentNullException.ThrowIfNull(kind);
        var place = states.ForUser(KeyOf(kind));
        place.Keep(placement);
        return place.FlushAsync();
    }

    /// <summary>Gets the application-wide identity of a kind's place in the editor database.</summary>
    /// <param name="kind">The kind.</param>
    /// <returns>The key.</returns>
    internal static SettingKey<string> KeyOf(ToolWindowKind kind) => new("Shell", "ToolWindow." + kind.Id);
}
