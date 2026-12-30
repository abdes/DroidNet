// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Editor.Models;
using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.ContentPipeline.Import;

/// <summary>A model cannot be cooked because its import record cannot be read. The message says why and what to do.</summary>
public sealed class ModelRecordUnreadableException : IOException
{
    /// <summary>The code of a record that cannot be read.</summary>
    public const string Code = AssetImportDiagnosticCodes.RecordUnreadable;

    /// <summary>Initializes a new instance of the <see cref="ModelRecordUnreadableException"/> class.</summary>
    public ModelRecordUnreadableException()
    {
    }

    /// <summary>Initializes a new instance of the <see cref="ModelRecordUnreadableException"/> class.</summary>
    /// <param name="message">Which record cannot be read, and why.</param>
    public ModelRecordUnreadableException(string message)
        : base(message)
    {
    }

    /// <summary>Initializes a new instance of the <see cref="ModelRecordUnreadableException"/> class.</summary>
    /// <param name="message">Which record cannot be read, and why.</param>
    /// <param name="innerException">The underlying failure.</param>
    public ModelRecordUnreadableException(string message, Exception innerException)
        : base(message, innerException)
    {
    }

    /// <summary>Initializes a new instance of the <see cref="ModelRecordUnreadableException"/> class.</summary>
    /// <param name="problem">The record's problem.</param>
    public ModelRecordUnreadableException(ModelImportRecordProblem problem)
        : base((problem ?? throw new ArgumentNullException(nameof(problem))).Message)
    {
    }
}
