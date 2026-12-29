// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Editor.Models;
using Oxygen.Managed.Assets.Diagnostics;
using Oxygen.Managed.Core;
using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.ContentPipeline.Import;

/// <summary>A model that is neither imported nor cooked because its import record cannot be read: a warning when reimporting
/// the model repairs it, an error when its settings are lost.</summary>
public sealed record UnreadableModelRecordProblem : AssetProblem
{
    /// <summary>Initializes a new instance of the <see cref="UnreadableModelRecordProblem"/> class.</summary>
    /// <param name="record">The record's problem.</param>
    public UnreadableModelRecordProblem(ModelImportRecordProblem record)
        : base(
            (record ?? throw new ArgumentNullException(nameof(record))).Recovered is null ? DiagnosticSeverity.Error : DiagnosticSeverity.Warning,
            AssetImportDiagnosticCodes.RecordUnreadable,
            record.Message)
    {
        this.Model = record.Identity ?? throw new ArgumentException("The record names no model.", nameof(record));
        this.Record = record;
        this.File = record.RecordPath;
    }

    /// <summary>Gets the model's identity.</summary>
    public AssetPath Model { get; }

    /// <summary>Gets why the record cannot be read, and what can be read of it.</summary>
    public ModelImportRecordProblem Record { get; }
}
