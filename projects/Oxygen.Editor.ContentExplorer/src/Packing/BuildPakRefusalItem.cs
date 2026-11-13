// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Editor.ContentPipeline.Packing;

namespace Oxygen.Editor.ContentExplorer.Packing;

/// <summary>A library that refuses a pak build, as the refusal lists it.</summary>
/// <param name="refusal">The refusal.</param>
public sealed class BuildPakRefusalItem(PakLibraryRefusal refusal)
{
    /// <summary>Gets the library's mount name.</summary>
    public string Library { get; } = refusal.Library;

    /// <summary>Gets what the library is bound to, or that it is bound to nothing.</summary>
    public string Location { get; } = refusal.Location?.FullPath ?? "Not bound";

    /// <summary>Gets the refusal's code.</summary>
    public string Code { get; } = refusal.Code;

    /// <summary>Gets why the library refuses the build.</summary>
    public string Reason { get; } = refusal.Reason switch
    {
        PakLibraryRefusalReason.LooseRoot => "Loose cooked root. A shipped pak depends only on library paks.",
        PakLibraryRefusalReason.LibraryProject => "Library project's .cooked folder. A shipped pak depends only on library paks.",
        _ => refusal.Message,
    };
}
