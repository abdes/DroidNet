// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace DroidNet.Docking.Detail;

/// <summary>
/// Gives the implementations behind the interfaces. Only those that a docker created are accepted.
/// </summary>
internal static class InternalImplExtensions
{
    /// <summary>
    /// Casts an <see cref="IDockable"/> to its concrete <see cref="Dockable"/> implementation.
    /// </summary>
    /// <param name="dockable">The <see cref="IDockable"/> to cast.</param>
    /// <returns>The concrete <see cref="Dockable"/> implementation.</returns>
    /// <exception cref="ArgumentException">
    /// Thrown when the <paramref name="dockable"/> is not of type <see cref="Dockable"/>.
    /// </exception>
    internal static Dockable AsDockable(this IDockable dockable)
    {
        ArgumentNullException.ThrowIfNull(dockable);
        return dockable as Dockable ?? throw new ArgumentException(
            $"Expecting an object that I created, i.e. `{typeof(Dockable)}`, but got an object of type `{dockable.GetType()}`",
            nameof(dockable));
    }

    /// <summary>
    /// Casts an <see cref="IDock"/> to its concrete <see cref="Dock"/> implementation.
    /// </summary>
    /// <param name="dock">The <see cref="IDock"/> to cast.</param>
    /// <returns>The concrete <see cref="Dock"/> implementation.</returns>
    /// <exception cref="ArgumentException">
    /// Thrown when the <paramref name="dock"/> is not of type <see cref="Dock"/>.
    /// </exception>
    internal static Dock AsDock(this IDock dock)
    {
        ArgumentNullException.ThrowIfNull(dock);
        return dock as Dock ?? throw new ArgumentException(
            $"Expecting an object that I created, i.e. `{typeof(Dock)}`, but got an object of type `{dock.GetType()}`",
            nameof(dock));
    }
}
