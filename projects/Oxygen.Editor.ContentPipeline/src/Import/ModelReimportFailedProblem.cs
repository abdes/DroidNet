// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Managed.Assets.Diagnostics;
using Oxygen.Managed.Core;
using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.ContentPipeline.Import;

/// <summary>A model whose last reimport failed: its products are those of an earlier import, or missing.</summary>
public sealed record ModelReimportFailedProblem : AssetProblem
{
    /// <summary>Initializes a new instance of the <see cref="ModelReimportFailedProblem"/> class.</summary>
    /// <param name="model">The model's identity.</param>
    /// <param name="reason">Why the reimport failed.</param>
    public ModelReimportFailedProblem(AssetPath model, string reason)
        : base(DiagnosticSeverity.Error, AssetImportDiagnosticCodes.ImportFailed, $"{model?.Name} could not be reimported. {reason}")
    {
        ArgumentNullException.ThrowIfNull(model);
        this.Model = model;
        this.Reason = reason;
    }

    /// <summary>Gets the model's identity.</summary>
    public AssetPath Model { get; }

    /// <summary>Gets why the reimport failed.</summary>
    public string Reason { get; }
}
