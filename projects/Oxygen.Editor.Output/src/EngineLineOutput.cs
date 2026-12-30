// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Controls.OutputConsole.Model;
using Oxygen.Editor.LivePreview.Consoles;
using Oxygen.Editor.Shell.Windows;

namespace Oxygen.Editor.Output;

/// <summary>
/// Adds each line that goes to an engine to the output buffer, and then what the engine has said, in its own words. The
/// Output panel comes forward with the line.
/// </summary>
internal sealed class EngineLineOutput : IDisposable
{
    /// <summary>What stands before a line, as in the palette.</summary>
    internal const string LinePrefix = "❯ ";

    /// <summary>The property of an entry, in its details, with everything that an answer holds beside its text.</summary>
    internal const string DataPropertyName = "Data";

    private readonly IEngineLineLog log;
    private readonly OutputLogBuffer buffer;
    private readonly IPlacementService placement;

    /// <summary>Initializes a new instance of the <see cref="EngineLineOutput"/> class.</summary>
    /// <param name="log">The lines typed for the session's engines, with their answers.</param>
    /// <param name="buffer">The buffer the Output panel shows.</param>
    /// <param name="placement">Brings the panel forward.</param>
    public EngineLineOutput(IEngineLineLog log, OutputLogBuffer buffer, IPlacementService placement)
    {
        ArgumentNullException.ThrowIfNull(log);
        this.log = log;
        this.buffer = buffer;
        this.placement = placement;
        log.LineLogged += this.OnLineLogged;
    }

    /// <inheritdoc />
    public void Dispose() => this.log.LineLogged -= this.OnLineLogged;

    private void OnLineLogged(object? sender, EngineLineLogEventArgs args)
    {
        this.buffer.Append(new OutputLogEntry
        {
            Timestamp = DateTimeOffset.Now,
            Level = PlayerLogOutput.LevelOf(args.Level),
            Source = args.Target == EngineTarget.Game ? OutputModule.PlayerSource : EngineConsoles.EditorLogSource,
            Message = args.IsTyped ? LinePrefix + args.Text : args.Text,
            Properties = args.Data.Length > 0 ? new Dictionary<string, object?>(StringComparer.Ordinal) { [DataPropertyName] = args.Data } : new Dictionary<string, object?>(StringComparer.Ordinal),
        });
        if (args.IsTyped)
        {
            _ = this.placement.ShowPanelAsync(OutputModule.PanelId);
        }
    }
}
