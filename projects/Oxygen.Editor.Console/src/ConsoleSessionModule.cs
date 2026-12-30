// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Composition;
using DryIoc;
using Oxygen.Editor.Console.Variables;
using Oxygen.Editor.Shell.Palette;
using Oxygen.Editor.Shell.Windows;

namespace Oxygen.Editor.Console;

/// <summary>
/// The engine's commands and variables in every window of a project session: in the command palette, and in the dialog of the
/// variables.
/// </summary>
public sealed class ConsoleSessionModule : IScopeModule<ISessionLayer>
{
    /// <inheritdoc />
    public IReadOnlyCollection<Type> Shadows => [];

    /// <inheritdoc />
    public IReadOnlyList<Type> Activation => [];

    /// <inheritdoc />
    public void Register(IRegistrator scope)
    {
        ArgumentNullException.ThrowIfNull(scope);
        scope.Register<IPaletteSource, EnginePaletteSource>(Reuse.Singleton);
        scope.Register<IEngineVariables, EngineVariablesWindow>(Reuse.Singleton);
    }
}
