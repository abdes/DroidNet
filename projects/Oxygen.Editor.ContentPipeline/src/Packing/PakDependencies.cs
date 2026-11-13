// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Collections.Immutable;

namespace Oxygen.Editor.ContentPipeline.Packing;

/// <summary>What the mount table gives a pak build: the paks it depends on, lowest first, or the libraries that stop it.</summary>
/// <param name="Paks">The dependency paks, lowest first: the engine content pak, then each library pak in priority order.</param>
/// <param name="Refusals">The libraries that stop the build, in priority order.</param>
public sealed record PakDependencies(ImmutableArray<PakDependency> Paks, ImmutableArray<PakLibraryRefusal> Refusals)
{
    /// <summary>Gets a value indicating whether a library stops the build.</summary>
    public bool IsRefused => !this.Refusals.IsEmpty;
}
