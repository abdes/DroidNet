// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.UI.Xaml;

namespace DroidNet.Controls;

/// <summary>Tells an element when it comes into a window and when it is gone from it.</summary>
/// <remarks>
///     WinUI raises <c>Unloaded</c> late. An element that goes to another place or window at once can be loaded there before it is
///     told that it left the former place, and what it does when it leaves then stops it in its new place. Here an element is
///     always told in pairs: it leaves the former place first, and then enters the new one.
/// </remarks>
public static class ElementPresence
{
    /// <summary>Runs an action each time an element has come into a window, and another each time it has left.</summary>
    /// <param name="element">The element. It is followed for as long as it lives.</param>
    /// <param name="enter">What to do in the window, such as to follow a view model. It runs at once when the element is loaded.</param>
    /// <param name="leave">What ends it. It runs once for each <paramref name="enter"/>, before the next one.</param>
    public static void WhileLoaded(this FrameworkElement element, Action enter, Action leave)
    {
        ArgumentNullException.ThrowIfNull(element);

        var stay = new Stay(enter, leave);
        element.Loaded += (_, _) => stay.OnLoaded();
        element.Unloaded += (_, _) => stay.OnUnloaded(element.IsLoaded);
        if (element.IsLoaded)
        {
            stay.OnLoaded();
        }
    }
}
