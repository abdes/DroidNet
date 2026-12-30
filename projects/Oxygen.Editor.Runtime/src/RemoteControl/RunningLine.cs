// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.Runtime.RemoteControl;

/// <summary>A line that has no answer yet.</summary>
public sealed class RunningLine : IDisposable
{
    private readonly CancellationTokenSource calledOff = new();

    /// <summary>Initializes a new instance of the <see cref="RunningLine"/> class.</summary>
    /// <param name="line">The line, as it was typed.</param>
    internal RunningLine(string line) => this.Line = line;

    /// <summary>Gets the line, as it was typed.</summary>
    public string Line { get; }

    /// <summary>Gets what tells the engine to stop.</summary>
    internal CancellationToken CancellationToken => this.calledOff.Token;

    /// <summary>Calls the line off. Its answer then says so.</summary>
    public void CallOff() => this.calledOff.Cancel();

    /// <inheritdoc />
    public void Dispose() => this.calledOff.Dispose();
}
