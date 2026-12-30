// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics.CodeAnalysis;
using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;
using Oxygen.Editor.Data.Services;
using Oxygen.Editor.Data.Settings;

namespace Oxygen.Editor.Shell.Windows;

/// <summary>Where the tool windows were when they were closed, for each kind. It is kept with the editor's settings.</summary>
/// <param name="settings">The editor settings.</param>
/// <param name="loggerFactory">The logger factory, if any.</param>
public sealed partial class ToolWindowPlacements(IEditorSettingsManager settings, ILoggerFactory? loggerFactory = null)
{
    private readonly ILogger logger = loggerFactory?.CreateLogger<ToolWindowPlacements>() ?? NullLogger<ToolWindowPlacements>.Instance;

    /// <summary>Gets where the last window of a kind was.</summary>
    /// <param name="kind">The kind.</param>
    /// <returns>The place, as Aura describes it, or <see langword="null"/> when none is kept.</returns>
    [SuppressMessage("Design", "CA1031:Do not catch general exception types", Justification = "A place that cannot be read is logged; the window opens over its owner.")]
    public async Task<string?> LoadAsync(ToolWindowKind kind)
    {
        ArgumentNullException.ThrowIfNull(kind);
        try
        {
            return await settings.LoadSettingAsync(KeyOf(kind), SettingContext.Application()).ConfigureAwait(true);
        }
        catch (Exception exception)
        {
            this.LogNotLoaded(exception, kind);
            return null;
        }
    }

    /// <summary>Keeps where a window of a kind is.</summary>
    /// <param name="kind">The kind.</param>
    /// <param name="placement">The place, as Aura describes it.</param>
    /// <returns>A task that completes when it is kept. It never fails.</returns>
    [SuppressMessage("Design", "CA1031:Do not catch general exception types", Justification = "A place that cannot be written is logged; it must not keep a window open.")]
    public async Task SaveAsync(ToolWindowKind kind, string placement)
    {
        ArgumentNullException.ThrowIfNull(kind);
        try
        {
            await settings.SaveSettingAsync(KeyOf(kind), placement, SettingContext.Application()).ConfigureAwait(true);
        }
        catch (Exception exception)
        {
            this.LogNotSaved(exception, kind);
        }
    }

    /// <summary>Gets the application-wide identity of a kind's place in the editor database.</summary>
    /// <param name="kind">The kind.</param>
    /// <returns>The key.</returns>
    internal static SettingKey<string> KeyOf(ToolWindowKind kind) => new("Shell", "ToolWindow." + kind.Id);
}
