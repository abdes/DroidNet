// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Editor.Data.Kept;
using Oxygen.Editor.Data.Settings;

namespace Oxygen.Editor.Controls;

/// <summary>Which sections the user has opened and closed, by their names, in every panel and project.</summary>
/// <remarks>
/// A panel gives it to the <see cref="PropertiesExpander"/>s in it with <see cref="PropertiesExpander.KeptInProperty"/>. It is
/// used on the UI thread.
/// </remarks>
public sealed class OpenSections
{
    /// <summary>The application-wide identity of the sections in the editor database.</summary>
    internal static readonly SettingKey<Dictionary<string, bool>> Key = new("Controls", "OpenSections");

    private readonly KeptState<Dictionary<string, bool>> kept;
    private readonly Dictionary<string, bool> sections = [with(StringComparer.Ordinal)];
    private readonly Task loading;

    /// <summary>Initializes a new instance of the <see cref="OpenSections"/> class and starts loading the sections.</summary>
    /// <param name="states">Keeps the sections from one start to the next.</param>
    public OpenSections(KeptStates states)
    {
        ArgumentNullException.ThrowIfNull(states);

        // A section that is opened or closed while the kept ones load is newer than they are.
        this.kept = states.ForUser(
            Key,
            new KeptStateOptions<Dictionary<string, bool>>
            {
                Merge = static (stored, change) => stored.Where(section => !change.ContainsKey(section.Key)).Concat(change).ToDictionary(StringComparer.Ordinal),
            });
        this.loading = this.LoadAsync();
    }

    /// <summary>Tells whether the user left a section open.</summary>
    /// <param name="section">The name of the section.</param>
    /// <returns>Whether it was open, or <see langword="null"/> when they never opened or closed it.</returns>
    public async Task<bool?> IsOpenAsync(string section)
    {
        await this.loading.ConfigureAwait(true);
        return this.sections.TryGetValue(section, out var isOpen) ? isOpen : null;
    }

    /// <summary>Keeps that the user opened or closed a section.</summary>
    /// <param name="section">The name of the section.</param>
    /// <param name="isOpen">Whether it is open now.</param>
    public void Keep(string section, bool isOpen)
    {
        ArgumentException.ThrowIfNullOrEmpty(section);
        this.sections[section] = isOpen;
        this.kept.Keep([with(this.sections, StringComparer.Ordinal)]);
    }

    private async Task LoadAsync()
    {
        foreach (var (section, isOpen) in await this.kept.LoadAsync().ConfigureAwait(true) ?? [])
        {
            this.sections[section] = isOpen;
        }
    }
}
