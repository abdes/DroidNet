// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Editor.Projects.Mounts;
using Oxygen.Managed.Assets.Diagnostics;
using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.ContentPipeline.Relocation;

/// <summary>An unresolved reference, as the Problems pane lists it.</summary>
public sealed record UnresolvedReferenceProblem : AssetProblem
{
    /// <summary>Initializes a new instance of the <see cref="UnresolvedReferenceProblem"/> class.</summary>
    /// <param name="reference">The unresolved reference.</param>
    public UnresolvedReferenceProblem(UnresolvedReference reference)
        : base(
            DiagnosticSeverity.Warning,
            (reference ?? throw new ArgumentNullException(nameof(reference))).Code,
            $"{RelocationPaths.GetDisplayName(reference.File.Name)} uses {NameOf(reference)}, {ReasonOf(reference)}")
    {
        this.Reference = reference;
        this.File = reference.File.FullPath;
        this.Name = NameOf(reference);
        this.Reason = ReasonOf(reference);
        this.Explanation = reference.Resolved is { } resolved && !string.Equals(resolved, reference.Written, StringComparison.Ordinal)
            ? $"{reference.Property} is '{reference.Written}', which is '{resolved}'."
            : $"{reference.Property} is '{reference.Written}'.";
    }

    /// <summary>Gets the unresolved reference.</summary>
    public UnresolvedReference Reference { get; }

    /// <summary>Gets the name of what the reference names, such as <c>Chair.ogeo</c>.</summary>
    public string Name { get; }

    /// <summary>Gets why the reference does not resolve, as the end of a sentence that names it.</summary>
    public string Reason { get; }

    private static string NameOf(UnresolvedReference reference)
        => reference.Written[(reference.Written.LastIndexOf('/') + 1)..] is { Length: > 0 } name ? name : $"'{reference.Written}'";

    // A code that is none of these is the reference grammar's: the text names nothing.
    private static string ReasonOf(UnresolvedReference reference)
        => reference.Code switch
        {
            AssetIdentityDiagnosticCodes.ResolveMissing or ReferenceCheck.ReferenceUnresolved => "which is not in the project",
            ReferenceCheck.ReferenceIntoProjectMount => "which belongs to one project, so shared content cannot use it",
            MountCodes.Unbound => "which is in a folder this computer has not located",
            MountCodes.FolderMissing => "which is in a folder that is missing",
            _ when reference.Resolved is null => "which is not a valid reference",
            _ => "which cannot be reached",
        };
}
