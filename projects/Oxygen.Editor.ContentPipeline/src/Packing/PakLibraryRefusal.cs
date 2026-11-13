// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Managed.Core;

namespace Oxygen.Editor.ContentPipeline.Packing;

/// <summary>A library that stops a pak build, with the code and message the refusal shows.</summary>
/// <param name="Library">The library's mount name.</param>
/// <param name="Reason">Why it stops the build.</param>
/// <param name="Location">What the mount is bound to, when it is bound to something.</param>
/// <param name="Code">The refusal's code: <see cref="PakBuildDiagnosticCodes.DependencyNotPak"/>, or the mount finding's.</param>
/// <param name="Message">The refusal's message.</param>
public sealed record PakLibraryRefusal(string Library, PakLibraryRefusalReason Reason, FileSystemPath? Location, string Code, string Message);
