// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.ContentExplorer.Packing;

/// <summary>A pak the build depends on, as the dialog lists it.</summary>
/// <param name="Library">The library's mount name.</param>
/// <param name="Path">The pak file.</param>
public sealed record BuildPakDependency(string Library, string Path);
