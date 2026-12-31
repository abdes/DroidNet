// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DryIoc;
using Microsoft.UI.Xaml;

namespace DroidNet.Routing.WinUI;

/// <summary>Takes the window that is registered in a container with the target as its key.</summary>
/// <param name="container">The container.</param>
internal sealed class KeyedWindowSource(IContainer container) : IWindowSource
{
    /// <inheritdoc/>
    public Window GetWindow(Target target) => container.Resolve<Window>(serviceKey: target);
}
