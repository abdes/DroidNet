// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Composition;
using DryIoc;

namespace Oxygen.Editor.Viewports.Settings;

/// <summary>
///     The viewports' preferences in the editor scope: transform gizmo snapping and space, per-user preferences kept
///     across projects, with serialized writes.
/// </summary>
public sealed class ViewportsSettingsModule : IScopeModule<IApplicationLayer>
{
    /// <inheritdoc />
    public IReadOnlyCollection<Type> Shadows => [];

    /// <inheritdoc />
    public IReadOnlyList<Type> Activation => [];

    /// <inheritdoc />
    public void Register(IRegistrator scope)
    {
        ArgumentNullException.ThrowIfNull(scope);
        scope.Register<TransformToolSettingsService>(Reuse.Singleton);
    }
}
