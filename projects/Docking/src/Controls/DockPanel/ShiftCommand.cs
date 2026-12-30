// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Windows.Input;
using Microsoft.UI.Input;
using Windows.System;
using Windows.UI.Core;

namespace DroidNet.Docking.Controls;

/// <summary>
/// The command of a button that does more while Shift is held. Both ways are possible at the same times.
/// </summary>
/// <param name="plain">What the button does.</param>
/// <param name="shifted">What it does with Shift.</param>
internal sealed partial class ShiftCommand(ICommand plain, ICommand shifted) : ICommand
{
    /// <inheritdoc/>
    public event EventHandler? CanExecuteChanged
    {
        add => plain.CanExecuteChanged += value;
        remove => plain.CanExecuteChanged -= value;
    }

    /// <inheritdoc/>
    public bool CanExecute(object? parameter) => plain.CanExecute(parameter);

    /// <inheritdoc/>
    public void Execute(object? parameter)
    {
        var isShiftDown = InputKeyboardSource.GetKeyStateForCurrentThread(VirtualKey.Shift).HasFlag(CoreVirtualKeyStates.Down);
        (isShiftDown ? shifted : plain).Execute(parameter);
    }
}
