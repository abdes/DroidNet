// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.LivePreview.Consoles;

/// <summary>The lines typed for an engine of the session, and what the engine has said, for whoever shows them.</summary>
/// <remarks>Its events are raised on the UI thread.</remarks>
public interface IEngineLineLog
{
    /// <summary>Occurs for each line that goes to an engine, and then for each answer.</summary>
    public event EventHandler<EngineLineLogEventArgs>? LineLogged;
}
