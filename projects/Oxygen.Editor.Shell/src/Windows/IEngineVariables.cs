// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.UI;

namespace Oxygen.Editor.Shell.Windows;

/// <summary>Shows the dialog in which an author changes the variables of the engines.</summary>
public interface IEngineVariables
{
    /// <summary>Opens the dialog of a window, or brings it to the front as it is.</summary>
    /// <param name="owner">The window.</param>
    /// <param name="onlyChanged">Whether it then shows only what somebody has changed in the engine that draws the viewports.</param>
    /// <returns>A task that completes when the dialog shows.</returns>
    public Task ShowAsync(WindowId owner, bool onlyChanged);
}
