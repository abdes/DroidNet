// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace DroidNet.Controls;

/// <summary>Makes pairs of what an element is told about its place, which can come in either order.</summary>
/// <param name="enter">What to do in a place.</param>
/// <param name="leave">What ends it.</param>
internal sealed class Stay(Action enter, Action leave)
{
    private bool isIn;

    /// <summary>The element was loaded, which also happens in a new place before it is told that it left the former one.</summary>
    public void OnLoaded()
    {
        this.End();
        this.isIn = true;
        enter();
    }

    /// <summary>The element was unloaded from a place.</summary>
    /// <param name="isLoaded">Whether it is loaded in another place by now.</param>
    public void OnUnloaded(bool isLoaded)
    {
        if (!isLoaded)
        {
            this.End();
        }
    }

    private void End()
    {
        if (this.isIn)
        {
            this.isIn = false;
            leave();
        }
    }
}
