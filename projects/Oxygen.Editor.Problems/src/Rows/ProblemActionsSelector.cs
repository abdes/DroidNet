// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;

namespace Oxygen.Editor.Problems.Rows;

/// <summary>Chooses the actions a row of the Problems panel shows, by the kind of its cause.</summary>
public sealed partial class ProblemActionsSelector : DataTemplateSelector
{
    /// <summary>Gets or sets the actions of a <see cref="LocatedProblemRow"/>.</summary>
    public DataTemplate? Located { get; set; }

    /// <summary>Gets or sets the actions of a <see cref="ReferenceProblemRow"/>.</summary>
    public DataTemplate? Reference { get; set; }

    /// <summary>Gets or sets the actions of a <see cref="ModelsToReimportRow"/>.</summary>
    public DataTemplate? ModelsToReimport { get; set; }

    /// <summary>Gets or sets the actions of a <see cref="LostModelSettingsRow"/>.</summary>
    public DataTemplate? LostModelSettings { get; set; }

    /// <inheritdoc/>
    protected override DataTemplate? SelectTemplateCore(object item)
        => item switch
        {
            LocatedProblemRow => this.Located,
            ReferenceProblemRow => this.Reference,
            ModelsToReimportRow => this.ModelsToReimport,
            LostModelSettingsRow => this.LostModelSettings,
            _ => null,
        };

    /// <inheritdoc/>
    protected override DataTemplate? SelectTemplateCore(object item, DependencyObject container) => this.SelectTemplateCore(item);
}
