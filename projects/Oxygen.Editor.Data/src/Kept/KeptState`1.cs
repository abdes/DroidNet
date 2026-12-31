// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics.CodeAnalysis;
using Oxygen.Editor.Data.Services;
using Oxygen.Editor.Data.Settings;

namespace Oxygen.Editor.Data.Kept;

/// <summary>
/// One record that the editor keeps in its database, such as how a panel shows its content. Its owner says what the record is, and
/// this class when it is read and written.
/// </summary>
/// <remarks>
/// A change is written shortly after the last of several ones, in order, and never before a load that is underway has ended, so
/// that what is stored is not lost. A failure is told and never thrown. It is used on one thread, that of its owner.
/// </remarks>
/// <typeparam name="T">The record, which is not changed after it was given.</typeparam>
public sealed class KeptState<T> : IUnwritten
    where T : class
{
    private readonly KeptStates states;
    private readonly IEditorSettingsManager settings;
    private readonly SettingKey<T> key;
    private readonly SettingContext context;
    private readonly Func<T, bool> belongs;
    private readonly KeptStateOptions<T> options;

    private Task loading = Task.CompletedTask;
    private Task writing = Task.CompletedTask;
    private TaskCompletionSource hurry = NewSignal();
    private long changes;
    private T? unwritten;

    /// <summary>Initializes a new instance of the <see cref="KeptState{T}"/> class.</summary>
    /// <param name="states">What writes the records of the editor before it closes.</param>
    /// <param name="settings">The settings of the editor, which have the record.</param>
    /// <param name="key">The key of the record.</param>
    /// <param name="context">For whom it is kept: the user, or a project.</param>
    /// <param name="belongs">Whether a stored record belongs to that project.</param>
    /// <param name="options">What the owner decides.</param>
    internal KeptState(
        KeptStates states,
        IEditorSettingsManager settings,
        SettingKey<T> key,
        SettingContext context,
        Func<T, bool> belongs,
        KeptStateOptions<T> options)
    {
        this.states = states;
        this.settings = settings;
        this.key = key;
        this.context = context;
        this.belongs = belongs;
        this.options = options;
    }

    /// <summary>Gets a value indicating whether the last change could not be written.</summary>
    public bool LastWriteFailed { get; private set; }

    /// <summary>Reads the record.</summary>
    /// <returns>
    /// The record, with the changes made meanwhile when its owner merges them. It is <see langword="null"/> when there is nothing to
    /// apply: none is stored, it cannot be used, or a change made meanwhile has replaced it.
    /// </returns>
    public async Task<T?> LoadAsync()
    {
        await this.FlushAsync().ConfigureAwait(true);

        var loaded = NewSignal();
        this.loading = loaded.Task;
        try
        {
            // Another owner of the same record may not have written its change yet.
            await this.states.FlushAsync(except: this).ConfigureAwait(true);
            var stored = await this.ReadAsync().ConfigureAwait(true);
            if (stored is null || this.unwritten is not { } change)
            {
                return stored;
            }

            return this.options.Merge is { } merge ? this.unwritten = merge(stored, change) : null;
        }
        finally
        {
            loaded.SetResult();
        }
    }

    /// <summary>Keeps a record from now on. It is written shortly after the last change.</summary>
    /// <param name="value">The record.</param>
    public void Keep(T value)
    {
        ArgumentNullException.ThrowIfNull(value);
        this.changes++;
        this.unwritten = value;
        this.states.Add(this);
        if (this.writing.IsCompleted)
        {
            this.writing = this.WriteAsync();
        }
    }

    /// <inheritdoc/>
    public async Task FlushAsync()
    {
        while (this.unwritten is not null || !this.writing.IsCompleted)
        {
            if (this.writing.IsCompleted)
            {
                this.writing = this.WriteAsync();
            }

            _ = this.hurry.TrySetResult();
            await this.writing.ConfigureAwait(true);
        }
    }

    private static TaskCompletionSource NewSignal() => new(TaskCreationOptions.RunContinuationsAsynchronously);

    [SuppressMessage("Design", "CA1031:Do not catch general exception types", Justification = "Whatever the store fails with is told, and the owner goes on with its defaults.")]
    private async Task<T?> ReadAsync()
    {
        T? stored;
        try
        {
            stored = await this.settings.LoadSettingAsync(this.key, this.context).ConfigureAwait(true);
        }
        catch (Exception failure)
        {
            this.Tell(KeptStateProblem.Unreadable, failure);
            return null;
        }

        if (stored is null || !this.belongs(stored))
        {
            return null;
        }

        if (this.options.IsUsable?.Invoke(stored) == false)
        {
            this.Tell(KeptStateProblem.Refused, new InvalidDataException($"The stored value of {this.key} is of another version, or is not valid."));
            return null;
        }

        return stored;
    }

    [SuppressMessage("Design", "CA1031:Do not catch general exception types", Justification = "Whatever the store fails with is told, and the next change is written.")]
    private async Task WriteAsync()
    {
        while (this.unwritten is not null)
        {
            await this.RestAsync().ConfigureAwait(true);
            await this.loading.ConfigureAwait(true);

            if (this.unwritten is not { } value)
            {
                break;
            }

            this.unwritten = null;
            try
            {
                await this.settings.SaveSettingAsync(this.key, value, this.context).ConfigureAwait(true);
                this.LastWriteFailed = false;
            }
            catch (Exception failure)
            {
                this.LastWriteFailed = true;
                this.Tell(KeptStateProblem.NotSaved, failure);
            }
        }

        this.states.Remove(this);
        this.hurry = NewSignal();
    }

    // Waits until no change has come for a while, or until somebody cannot wait.
    private async Task RestAsync()
    {
        long seen;
        do
        {
            seen = this.changes;
            _ = await Task.WhenAny(this.states.RestAsync(), this.hurry.Task).ConfigureAwait(true);
        }
        while (seen != this.changes && !this.hurry.Task.IsCompleted);
    }

    private void Tell(KeptStateProblem problem, Exception exception)
    {
        if (this.options.Failed is { } tell)
        {
            tell(new KeptStateFailure(problem, exception));
        }
        else
        {
            this.states.Log(this.key.ToString(), problem, exception);
        }
    }
}
