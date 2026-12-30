// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Editor.Data.Kept;
using Oxygen.Editor.Data.Settings;

namespace Oxygen.Editor.Shell.Palette;

/// <summary>The lines typed in the palette, each once, the latest last. They are kept with the editor's settings.</summary>
public sealed class PaletteHistory
{
    /// <summary>The most lines that are kept.</summary>
    internal const int Capacity = 100;

    /// <summary>The application-wide identity of the lines in the editor database.</summary>
    internal static readonly SettingKey<string[]> Key = new("Shell", "PaletteLines");

    private readonly KeptState<string[]> kept;
    private readonly Task loading;

    /// <summary>Initializes a new instance of the <see cref="PaletteHistory"/> class and starts loading the lines.</summary>
    /// <param name="states">Keeps the lines from one start to the next.</param>
    public PaletteHistory(KeptStates states)
    {
        ArgumentNullException.ThrowIfNull(states);

        // A line typed while the kept ones load comes after them.
        this.kept = states.ForUser(Key, new KeptStateOptions<string[]> { Merge = static (stored, typed) => Latest([.. stored, .. typed]) });
        this.loading = this.LoadAsync();
    }

    /// <summary>Gets the lines, the latest last.</summary>
    public IReadOnlyList<string> Lines { get; private set; } = [];

    /// <summary>Adds the line that was typed now.</summary>
    /// <param name="line">The line.</param>
    public void Add(string line)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(line);
        var lines = Latest([.. this.Lines, line]);
        this.Lines = lines;
        this.kept.Keep(lines);
    }

    /// <summary>Waits until the lines are loaded, and the ones typed since are written.</summary>
    /// <returns>A task that completes then. It never fails.</returns>
    internal async Task FlushAsync()
    {
        await this.loading.ConfigureAwait(true);
        await this.kept.FlushAsync().ConfigureAwait(true);
    }

    private static string[] Latest(string[] lines)
        => [.. lines.AsEnumerable().Reverse().Distinct(StringComparer.Ordinal).Take(Capacity).Reverse()];

    private async Task LoadAsync()
    {
        if (await this.kept.LoadAsync().ConfigureAwait(true) is { } lines)
        {
            this.Lines = lines;
        }
    }
}
