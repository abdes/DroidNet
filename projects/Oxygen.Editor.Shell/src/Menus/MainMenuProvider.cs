// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Aura.Decoration;
using DroidNet.Controls.Menus;
using Microsoft.Extensions.Logging;

namespace Oxygen.Editor.Shell.Menus;

/// <summary>Makes the main menu of each workspace window. It is empty until the window's <see cref="MainMenuPresenter"/> fills it.</summary>
/// <param name="loggerFactory">The logger factory, if any.</param>
public sealed class MainMenuProvider(ILoggerFactory? loggerFactory = null) : IMenuProvider
{
    /// <summary>The identity by which a window's decoration asks for the menu.</summary>
    public const string Id = "Oxygen.Editor.MainMenu";

    /// <inheritdoc/>
    public string ProviderId => Id;

    /// <inheritdoc/>
    public IMenuSource CreateMenuSource() => new MenuBuilder(loggerFactory).Build();
}
