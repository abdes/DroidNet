// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Text.Json.Nodes;

namespace Oxygen.Editor.Runtime.RemoteControl;

/// <summary>The commands of one engine: the one that draws the viewports, or that of the running game.</summary>
/// <remarks>It is used on the UI thread, and raises its events there.</remarks>
public interface IEngineCommands
{
    /// <summary>Occurs when <see cref="IsAvailable"/> has changed.</summary>
    public event EventHandler? AvailabilityChanged;

    /// <summary>Occurs after commands have run in the engine, whoever sent them.</summary>
    public event EventHandler<CommandRanEventArgs>? CommandRan;

    /// <summary>Gets a value indicating whether there is an engine that answers.</summary>
    public bool IsAvailable { get; }

    /// <summary>Runs a command and gives the engine's answer, whether the command worked or not.</summary>
    /// <param name="command">The command's name, such as <c>cvar.get</c>.</param>
    /// <param name="arguments">Its arguments by name, or <see langword="null"/>.</param>
    /// <param name="cancellationToken">Calls the command off; the answer then says so.</param>
    /// <returns>The answer.</returns>
    /// <exception cref="EngineCommandException">There is no engine to answer, or it ended before it did.</exception>
    /// <exception cref="OperationCanceledException">The command was called off before it was sent.</exception>
    public Task<EngineAnswer> RunAsync(string command, JsonObject? arguments, CancellationToken cancellationToken);
}
