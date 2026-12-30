// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics.CodeAnalysis;
using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;
using Oxygen.Editor.Data.Services;
using Oxygen.Editor.Data.Settings;

namespace Oxygen.Editor.Shell.Palette;

/// <summary>The lines typed in the palette, each once, the latest last. They are kept with the editor's settings.</summary>
public sealed partial class PaletteHistory
{
    /// <summary>The most lines that are kept.</summary>
    internal const int Capacity = 100;

    /// <summary>The application-wide identity of the lines in the editor database.</summary>
    internal static readonly SettingKey<string[]> Key = new("Shell", "PaletteLines");

    private readonly IEditorSettingsManager? settings;
    private readonly ILogger logger;
    private Task persistence;

    /// <summary>Initializes a new instance of the <see cref="PaletteHistory"/> class and starts loading the lines.</summary>
    /// <param name="settings">The editor settings; without them, the lines are kept for the session only.</param>
    /// <param name="loggerFactory">The logger factory, if any.</param>
    public PaletteHistory(IEditorSettingsManager? settings = null, ILoggerFactory? loggerFactory = null)
    {
        this.settings = settings;
        this.logger = loggerFactory?.CreateLogger<PaletteHistory>() ?? NullLogger<PaletteHistory>.Instance;
        this.persistence = this.LoadAsync();
    }

    /// <summary>Gets the lines, the latest last.</summary>
    public IReadOnlyList<string> Lines { get; private set; } = [];

    /// <summary>Gets the load and the writes begun so far; it never fails.</summary>
    internal Task Persistence => this.persistence;

    /// <summary>Adds the line that was typed now.</summary>
    /// <param name="line">The line.</param>
    public void Add(string line)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(line);
        this.Lines = Latest((string[])[.. this.Lines, line]);
        this.persistence = this.SaveAfterAsync(this.persistence);
    }

    private static string[] Latest(IEnumerable<string> lines)
        => [.. lines.Reverse().Distinct(StringComparer.Ordinal).Take(Capacity).Reverse()];

    // A line typed while the kept ones load comes after them.
    [SuppressMessage("Design", "CA1031:Do not catch general exception types", Justification = "Lines that cannot be read are logged; the palette works without them.")]
    private async Task LoadAsync()
    {
        if (this.settings is null)
        {
            return;
        }

        try
        {
            var kept = await this.settings.LoadSettingAsync(Key, SettingContext.Application()).ConfigureAwait(true);
            this.Lines = Latest((string[])[.. kept ?? [], .. this.Lines]);
        }
        catch (Exception exception)
        {
            this.LogNotLoaded(exception);
        }
    }

    [SuppressMessage("Design", "CA1031:Do not catch general exception types", Justification = "Lines that cannot be written are logged; they stay for the session.")]
    private async Task SaveAfterAsync(Task previous)
    {
        await previous.ConfigureAwait(true);
        if (this.settings is null)
        {
            return;
        }

        try
        {
            await this.settings.SaveSettingAsync(Key, [.. this.Lines], SettingContext.Application()).ConfigureAwait(true);
        }
        catch (Exception exception)
        {
            this.LogNotSaved(exception);
        }
    }
}
