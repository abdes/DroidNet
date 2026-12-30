// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DryIoc;

namespace DroidNet.Aura.Docking;

/// <summary>
/// Registers the docking hosts of Aura.
/// </summary>
public static class DependencyInjectionExtensions
{
    /// <summary>
    /// Registers the <see cref="AuraDockingHostFactory"/>. It needs Aura with its drag services, and the spatial mapping.
    /// </summary>
    /// <param name="container">The container.</param>
    /// <returns>The same container.</returns>
    /// <example>
    /// <code><![CDATA[
    /// container
    ///     .WithAura(options => options.WithDrag())
    ///     .WithSpatialMapping()
    ///     .WithAuraDocking();
    /// ]]></code>
    /// </example>
    public static IContainer WithAuraDocking(this IContainer container)
    {
        ArgumentNullException.ThrowIfNull(container);

        container.Register<AuraDockingHostFactory>(Reuse.Singleton);
        return container;
    }
}
