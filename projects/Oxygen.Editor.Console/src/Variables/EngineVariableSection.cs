// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using CommunityToolkit.Mvvm.ComponentModel;

namespace Oxygen.Editor.Console.Variables;

/// <summary>The variables of one domain, with a heading over those whose names share the parts after it.</summary>
/// <param name="domain">The domain.</param>
internal sealed partial class EngineVariableSection(EngineDomain domain) : ObservableObject
{
    /// <summary>Gets the domain.</summary>
    public EngineDomain Domain { get; } = domain;

    /// <summary>Gets or sets a value indicating whether the section is open.</summary>
    [ObservableProperty]
    public partial bool IsExpanded { get; set; }

    /// <summary>Gets the variables, those without a heading first.</summary>
    [ObservableProperty]
    public partial IReadOnlyList<EngineVariableGroup> Groups { get; private set; } = [];

    /// <summary>Gets how many of its variables are changed, in words; empty for none.</summary>
    [ObservableProperty]
    public partial string ChangedText { get; private set; } = string.Empty;

    /// <summary>Shows some variables of the domain. The groups stay as they are when they show the same.</summary>
    /// <param name="cards">The variables.</param>
    public void Show(IEnumerable<EngineVariableCard> cards)
    {
        var groups = cards
            .GroupBy(static card => card.Heading, StringComparer.Ordinal)
            .OrderBy(static group => group.Key, StringComparer.Ordinal)
            .Select(static group => new EngineVariableGroup(group.Key, (EngineVariableCard[])[.. group.OrderBy(static card => card.Variable.Name, StringComparer.Ordinal)]))
            .ToArray();
        var changed = groups.Sum(static group => group.Cards.Count(static card => card.IsChanged));
        this.ChangedText = changed == 0 ? string.Empty : $"{changed} changed";
        if (groups.Length != this.Groups.Count || !groups.Zip(this.Groups).All(static pair => pair.First.ShowsTheSameAs(pair.Second)))
        {
            this.Groups = groups;
        }
    }
}
