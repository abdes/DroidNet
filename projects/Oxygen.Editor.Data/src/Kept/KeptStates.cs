// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;
using Oxygen.Editor.Data.Services;
using Oxygen.Editor.Data.Settings;

namespace Oxygen.Editor.Data.Kept;

/// <summary>
/// Keeps what people arrange in the editor from one start to the next. A part of the editor asks for a <see cref="KeptState{T}"/>
/// with its record, and whoever closes a window has all changes written before.
/// </summary>
/// <param name="settings">The settings of the editor.</param>
/// <param name="loggerFactory">The logger factory, if any.</param>
/// <param name="time">Measures how long changes rest; by default, the time of the system.</param>
public sealed partial class KeptStates(IEditorSettingsManager settings, ILoggerFactory? loggerFactory = null, TimeProvider? time = null)
{
    /// <summary>How long nothing changes before a record is written.</summary>
    internal static readonly TimeSpan RestTime = TimeSpan.FromMilliseconds(500);

    private readonly ILogger logger = loggerFactory?.CreateLogger<KeptStates>() ?? NullLogger<KeptStates>.Instance;

    // Every owner uses its record on its own thread, and all of them share this set.
    private readonly Lock gate = new();
    private readonly HashSet<IUnwritten> unwritten = [];

    /// <summary>Gets a record that is kept for the user, in every project.</summary>
    /// <typeparam name="T">The record.</typeparam>
    /// <param name="key">The key of the record.</param>
    /// <param name="options">What the owner decides about it.</param>
    /// <returns>The record's state.</returns>
    public KeptState<T> ForUser<T>(SettingKey<T> key, KeptStateOptions<T>? options = null)
        where T : class
        => new(this, settings, key, SettingContext.Application(), static _ => true, options ?? new());

    /// <summary>Gets a record that is kept for one project.</summary>
    /// <typeparam name="T">The record.</typeparam>
    /// <param name="key">The key of the record.</param>
    /// <param name="project">The settings of the project.</param>
    /// <param name="projectId">The identity of the project. A record of another one is ignored.</param>
    /// <param name="options">What the owner decides about it.</param>
    /// <returns>The record's state.</returns>
    public KeptState<T> ForProject<T>(SettingKey<T> key, SettingContext project, Guid projectId, KeptStateOptions<T>? options = null)
        where T : class, IProjectRecord
        => new(this, settings, key, project, record => record.ProjectId == projectId, options ?? new());

    /// <summary>Writes every change that is not written yet.</summary>
    /// <returns>A task that completes when they are written. It never fails.</returns>
    public Task FlushAsync() => this.FlushAsync(except: null);

    /// <summary>Writes the changes of the other records.</summary>
    /// <param name="except">The record that is left out.</param>
    /// <returns>A task that completes when they are written.</returns>
    internal Task FlushAsync(IUnwritten? except)
    {
        // A record leaves the set when it is written, which can be at once.
        IUnwritten[] others;
        lock (this.gate)
        {
            others = [.. this.unwritten.Where(state => state != except)];
        }

        return Task.WhenAll(others.Select(static state => state.FlushAsync()));
    }

    /// <summary>Notes a record with a change that is not written yet.</summary>
    /// <param name="state">The record's state.</param>
    internal void Add(IUnwritten state)
    {
        lock (this.gate)
        {
            _ = this.unwritten.Add(state);
        }
    }

    /// <summary>Forgets a record whose changes are all written.</summary>
    /// <param name="state">The record's state.</param>
    internal void Remove(IUnwritten state)
    {
        lock (this.gate)
        {
            _ = this.unwritten.Remove(state);
        }
    }

    /// <summary>Waits as long as changes rest.</summary>
    /// <returns>A task that completes then.</returns>
    internal Task RestAsync() => Task.Delay(RestTime, time ?? TimeProvider.System);
}
