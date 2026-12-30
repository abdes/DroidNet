// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;

namespace Oxygen.Editor.Problems.Rows;

/// <summary>Chooses what an expanded row of the Problems panel shows, by its <see cref="ProblemRow.Details"/>.</summary>
public sealed partial class ProblemDetailsSelector : DataTemplateSelector
{
    /// <summary>Gets or sets the template of a <see cref="ProblemDiagnostic"/>.</summary>
    public DataTemplate? Diagnostic { get; set; }

    /// <summary>Gets or sets the template of the places of a <see cref="ReferenceProblemRow"/>.</summary>
    public DataTemplate? Places { get; set; }

    /// <summary>Gets or sets the template of the models of a <see cref="ModelsToReimportRow"/>.</summary>
    public DataTemplate? Models { get; set; }

    /// <inheritdoc/>
    protected override DataTemplate? SelectTemplateCore(object item)
        => item switch
        {
            ProblemDiagnostic => this.Diagnostic,
            ReferenceProblemRow => this.Places,
            ModelsToReimportRow => this.Models,
            _ => null,
        };

    /// <inheritdoc/>
    protected override DataTemplate? SelectTemplateCore(object item, DependencyObject container) => this.SelectTemplateCore(item);
}
