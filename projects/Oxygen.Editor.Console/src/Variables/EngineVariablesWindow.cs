// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.UI;
using Oxygen.Editor.LivePreview.Consoles;
using Oxygen.Editor.LivePreview.Session;
using Oxygen.Editor.Shell.Windows;
using Windows.Foundation;

namespace Oxygen.Editor.Console.Variables;

/// <summary>Shows the variables of the session's engines in a tool window beside the window that asks.</summary>
/// <param name="toolWindows">The tool windows of the session.</param>
/// <param name="consoles">The consoles of its engines.</param>
/// <param name="preview">The preview, which starts the engine again when it has stopped.</param>
internal sealed class EngineVariablesWindow(IToolWindows toolWindows, EngineConsoles consoles, PreviewSession preview) : IEngineVariables
{
    private static readonly ToolWindowKind Kind = new("EngineVariables", "Engine Variables", new Size(572, 560), new Size(320, 240));

    /// <inheritdoc/>
    public async Task ShowAsync(WindowId owner, bool onlyChanged)
    {
        var view = await toolWindows.ShowAsync(Kind, owner, this.CreateView).ConfigureAwait(true);
        if (onlyChanged)
        {
            view?.ViewModel.ShowChangedOfEditor();
        }
    }

    private EngineVariablesView CreateView() => new(new(consoles, () => preview.RetryAsync()));
}
