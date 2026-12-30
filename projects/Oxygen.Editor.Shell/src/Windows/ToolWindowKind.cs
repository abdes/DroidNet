// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Windows.Foundation;

namespace Oxygen.Editor.Shell.Windows;

/// <summary>A kind of tool window: a window of the editor shows at most one of each.</summary>
/// <param name="Id">Its identity, under which its place is kept.</param>
/// <param name="Title">The title of its windows.</param>
/// <param name="Size">The size of the first one, in device-independent pixels.</param>
/// <param name="MinimumSize">How small it can be made, in device-independent pixels.</param>
public sealed record ToolWindowKind(string Id, string Title, Size Size, Size MinimumSize);
