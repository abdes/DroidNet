// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.ContentPipeline.Packing;

/// <summary>Why a library stops a pak build.</summary>
public enum PakLibraryRefusalReason
{
    /// <summary>The library is bound to a loose cooked root.</summary>
    LooseRoot,

    /// <summary>The library is bound to a library project's <c>.cooked</c> folder.</summary>
    LibraryProject,

    /// <summary>The library is unbound, missing or invalid: its mount finding says why.</summary>
    Unavailable,
}
