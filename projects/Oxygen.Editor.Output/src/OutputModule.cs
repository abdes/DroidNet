// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DryIoc;
using Oxygen.Editor.Shell.Commands;
using Oxygen.Editor.Shell.Contributions;

namespace Oxygen.Editor.Output;

/// <summary>
/// The Output panel: the editor's log, and from the window's start the player's, and the lines typed for an engine with
/// their answers.
/// </summary>
public sealed class OutputModule : IFeatureModule
{
    /// <summary>The Output panel's identity.</summary>
    public const string PanelId = "log";

    /// <summary>The source of the player's entries in the output buffer.</summary>
    public const string PlayerSource = "Player";

    /// <inheritdoc />
    public IReadOnlyList<PanelDescriptor> Panels { get; } = (PanelDescriptor[])[new(PanelId, "Output", typeof(OutputViewModel))];

    /// <inheritdoc />
    public IReadOnlyList<CommandDescriptor> Commands { get; } = [];

    /// <inheritdoc />
    public IReadOnlyCollection<Type> Shadows => [];

    /// <inheritdoc />
    /// <remarks>
    /// The player's log and the lines reach the buffer whether or not the panel shows. A line brings the panel forward.
    /// </remarks>
    public IReadOnlyList<Type> Activation { get; } = (Type[])[typeof(PlayerLogOutput), typeof(EngineLineOutput)];

    /// <inheritdoc />
    public void Register(IRegistrator scope)
    {
        ArgumentNullException.ThrowIfNull(scope);
        scope.Register<OutputViewModel>(Reuse.Singleton);
        scope.Register<OutputView>(Reuse.Transient);
        scope.Register<PlayerLogOutput>(Reuse.Singleton);
        scope.Register<EngineLineOutput>(Reuse.Singleton);
    }
}
