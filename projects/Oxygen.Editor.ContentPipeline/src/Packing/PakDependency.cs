// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Managed.Core;

namespace Oxygen.Editor.ContentPipeline.Packing;

/// <summary>A pak a build depends on, as PakTool's <c>--dependency-pak</c> names it.</summary>
/// <param name="Library">The library's mount name; <c>Engine</c> for the engine content pak.</param>
/// <param name="Pak">The pak file.</param>
public sealed record PakDependency(string Library, FileSystemPath Pak);
