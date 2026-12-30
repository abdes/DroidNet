// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Docking;
using Microsoft.UI.Xaml;

namespace DroidNet.Routing.Debugger.UI.WorkSpace;

/// <summary>
/// Makes the host of the docks of the workspace. The application gives it, because it knows its windows.
/// </summary>
/// <param name="show">Shows the docks in the workspace.</param>
/// <returns>The host.</returns>
public delegate IDockingHost CreateDockingHost(Action<UIElement> show);
