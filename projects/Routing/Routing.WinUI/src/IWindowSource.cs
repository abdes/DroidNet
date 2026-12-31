// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.UI.Xaml;

namespace DroidNet.Routing.WinUI;

/// <summary>
/// Gives the router the window of a target. An application that makes its windows in its own way registers one of these after
/// <see cref="HostBuilderExtensions.ConfigureRouter"/>, in the place of the one that is there.
/// </summary>
/// <remarks>
/// Without it, the router takes the <see cref="Window"/> that is registered in the container with the target as its key.
/// </remarks>
public interface IWindowSource
{
    /// <summary>Gets the window of a target.</summary>
    /// <param name="target">The target of a navigation.</param>
    /// <returns>The window that the target has already, or a new one that is not shown yet.</returns>
    public Window GetWindow(Target target);
}
