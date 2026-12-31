// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.UI;

namespace Oxygen.Editor.Shell.Documents;

/// <summary>Opens the windows that documents have for themselves.</summary>
public interface IDocumentWindows
{
    /// <summary>Opens a document window without a document, where one was before.</summary>
    /// <param name="placement">The position, as Aura described it.</param>
    /// <returns>The window, or <see langword="null"/> when it did not open.</returns>
    public Task<WindowId?> OpenAsync(string placement);
}
