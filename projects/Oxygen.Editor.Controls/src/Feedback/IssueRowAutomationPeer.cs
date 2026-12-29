// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;

namespace Oxygen.Editor.Controls;

/// <summary>Tells assistive technology whether an <see cref="IssueRow"/> is expanded, and expands or collapses it.</summary>
/// <param name="owner">The row.</param>
public sealed partial class IssueRowAutomationPeer(IssueRow owner) : FrameworkElementAutomationPeer(owner), IExpandCollapseProvider
{
    /// <inheritdoc />
    public ExpandCollapseState ExpandCollapseState
        => !owner.CanExpand ? ExpandCollapseState.LeafNode : owner.IsExpanded ? ExpandCollapseState.Expanded : ExpandCollapseState.Collapsed;

    /// <inheritdoc />
    public void Collapse() => owner.IsExpanded = false;

    /// <inheritdoc />
    public void Expand() => owner.IsExpanded = true;

    /// <inheritdoc />
    protected override AutomationControlType GetAutomationControlTypeCore() => AutomationControlType.Group;

    /// <inheritdoc />
    protected override string GetClassNameCore() => nameof(IssueRow);

    /// <inheritdoc />
    protected override object GetPatternCore(PatternInterface patternInterface)
        => patternInterface == PatternInterface.ExpandCollapse ? this : base.GetPatternCore(patternInterface);
}
