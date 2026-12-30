// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.LivePreview.Consoles;

/// <summary>The engine that lines go to.</summary>
public enum EngineTarget
{
    /// <summary>The engine that draws the viewports.</summary>
    Editor,

    /// <summary>The engine of the running game.</summary>
    Game,
}
