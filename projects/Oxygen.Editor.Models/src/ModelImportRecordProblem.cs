// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Managed.Core;

namespace Oxygen.Editor.Models;

/// <summary>A model import record that could not be read, or whose source is in a mount this machine has not bound.</summary>
/// <param name="RecordPath">The record's full path.</param>
/// <param name="Reason">Why it could not be read.</param>
public sealed record ModelImportRecordProblem(string RecordPath, string Reason)
{
    /// <summary>Gets the model's identity; null when the file is named as a record but names no model.</summary>
    public AssetPath? Identity { get; init; }

    /// <summary>Gets the record with the parts of it that can be read, which reimporting the model writes; null when too
    /// little can, and importing the model again starts from new settings.</summary>
    public ModelImportRecord? Recovered { get; init; }

    /// <summary>Gets a value indicating whether <see cref="Recovered"/> holds everything the user chose: only what an import
    /// establishes is lost.</summary>
    public bool KeepsUserChoices { get; init; }

    /// <summary>Gets a value indicating whether the file itself could not be opened, such as one another program holds:
    /// what it contains is not known to be wrong, so nothing may replace it.</summary>
    public bool IsInaccessible { get; init; }

    /// <summary>Gets the record's source as it spells it, a mount path, when its mount is not bound on this machine; the
    /// record itself is readable. Null when the record could not be read.</summary>
    public string? UnboundSource { get; init; }

    /// <summary>Gets the record's source as it spells it when the reference grammar refuses it; null otherwise.</summary>
    public string? RefusedSource { get; init; }

    /// <summary>Gets the code of the refusal of <see cref="RefusedSource"/>.</summary>
    public string? RefusalCode { get; init; }

    /// <summary>Gets what is wrong and what to do about it, for the user.</summary>
    public string Message
    {
        get
        {
            var remedy = this.IsInaccessible ? "Try again when no other program uses it."
                : this.Recovered is null ? "Import the model again to choose its settings."
                : "Reimport the model to write them again with everything that can be read.";
            return $"The import settings of {this.Identity?.Name ?? Path.GetFileName(this.RecordPath)} cannot be read. {this.Reason} {remedy}";
        }
    }
}
