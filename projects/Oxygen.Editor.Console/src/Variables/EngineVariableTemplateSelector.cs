// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Oxygen.Editor.Runtime.RemoteControl;

namespace Oxygen.Editor.Console.Variables;

/// <summary>Chooses how a group shows, with a heading or without, and the card that fits what a variable's value is.</summary>
internal sealed partial class EngineVariableTemplateSelector : DataTemplateSelector
{
    /// <summary>Gets or sets the template of a group with a heading.</summary>
    public DataTemplate? HeadedGroup { get; set; }

    /// <summary>Gets or sets the template of the variables without a heading.</summary>
    public DataTemplate? PlainGroup { get; set; }

    /// <summary>Gets or sets the template of a variable that is on or off.</summary>
    public DataTemplate? OnOff { get; set; }

    /// <summary>Gets or sets the template of a number.</summary>
    public DataTemplate? Number { get; set; }

    /// <summary>Gets or sets the template of a variable that accepts a few values.</summary>
    public DataTemplate? Choice { get; set; }

    /// <summary>Gets or sets the template of a text.</summary>
    public DataTemplate? Text { get; set; }

    /// <inheritdoc/>
    protected override DataTemplate? SelectTemplateCore(object item) => item switch
    {
        EngineVariableCard { Variable.Kind: EngineVariableKind.OnOff } => this.OnOff,
        EngineVariableCard { Variable.Kind: EngineVariableKind.WholeNumber or EngineVariableKind.Number } => this.Number,
        EngineVariableCard { Variable.Choices.Count: > 0 } => this.Choice,
        EngineVariableCard => this.Text,
        EngineVariableGroup { Heading.Length: > 0 } => this.HeadedGroup,
        _ => this.PlainGroup,
    };

    /// <inheritdoc/>
    protected override DataTemplate? SelectTemplateCore(object item, DependencyObject container) => this.SelectTemplateCore(item);
}
