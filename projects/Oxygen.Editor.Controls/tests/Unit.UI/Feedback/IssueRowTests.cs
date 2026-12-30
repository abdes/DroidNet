// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using CommunityToolkit.WinUI;
using DroidNet.Tests;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using Oxygen.Editor.Controls.Feedback;
using Windows.Foundation;

namespace Oxygen.Editor.Controls.Unit.UI.Tests.Feedback;

/// <summary>
/// An issue row shows its whole message, its severity as an icon, its actions, and its details once its header is clicked;
/// while the issue is being fixed it shows the progress instead of both.
/// </summary>
[TestClass]
internal sealed class IssueRowTests : VisualUserInterfaceTests
{
    [TestMethod]
    public Task ALongMessageWrapsInsteadOfBeingCutOff() => EnqueueAsync(async () =>
    {
        var row = new IssueRow { Message = string.Join(' ', Enumerable.Repeat("The import settings of chair.fbx cannot be read.", 6)) };
        await LoadTestContentAsync(new Grid { Width = 300, Children = { row } }).ConfigureAwait(true);

        var message = row.FindDescendant<TextBlock>(text => string.Equals(text.Text, row.Message, StringComparison.Ordinal))!;

        _ = message.IsTextTrimmed.Should().BeFalse();
        _ = message.ActualHeight.Should().BeGreaterThan(message.FontSize * 2);
    });

    [TestMethod]
    public Task AClickOnTheHeaderCreatesAndShowsTheDetails() => EnqueueAsync(async () =>
    {
        var details = new TextBlock { Text = "Where it is" };
        var row = new IssueRow { Message = "Something is wrong", Details = details };
        await LoadTestContentAsync(new Grid { Width = 400, Children = { row } }).ConfigureAwait(true);
        var header = Part<Button>(row, "PART_Header");
        _ = Part<ContentControl>(row, "PART_Details").Content.Should().BeNull("nobody opened the row yet");

        ((IInvokeProvider)new ButtonAutomationPeer(header).GetPattern(PatternInterface.Invoke)).Invoke();
        await WaitForRenderAsync().ConfigureAwait(true);
        row.UpdateLayout();

        _ = row.IsExpanded.Should().BeTrue();
        _ = row.FindDescendants().Should().Contain(details);
        _ = AutomationProperties.GetName(header).Should().Be("Show less");
    });

    /// <summary>A list creates a row before it gives it its content, so a template chosen only once would be none.</summary>
    /// <returns>The asynchronous regression test.</returns>
    [TestMethod]
    public Task ActionsAndDetailsGivenAfterTheRowIsShown_UseTheTemplatesOfTheirSelectors() => EnqueueAsync(async () =>
    {
        var row = new IssueRow { Message = "Listed", ActionsTemplateSelector = new TextSelector("Repair"), DetailsTemplateSelector = new TextSelector("Reason"), IsExpanded = true };
        await LoadTestContentAsync(new Grid { Width = 400, Children = { row } }).ConfigureAwait(true);

        row.Actions = new object();
        row.Details = new object();
        await WaitForRenderAsync().ConfigureAwait(true);
        row.UpdateLayout();

        _ = row.FindDescendants().OfType<TextBlock>().Select(static text => text.Text).Should().Contain(["Repair", "Reason"]);
    });

    [TestMethod]
    public Task ARowWithoutDetailsKeepsThePlaceOfTheArrowOnlyWhenAsked() => EnqueueAsync(async () =>
    {
        var plain = new IssueRow { Message = "First" };
        var aligned = new IssueRow { Message = "Second", ReservesExpander = true };
        await LoadTestContentAsync(new StackPanel { Width = 400, Children = { plain, aligned } }).ConfigureAwait(true);

        _ = Part<FrameworkElement>(plain, "PART_Arrow").Visibility.Should().Be(Visibility.Collapsed);
        var kept = Part<FrameworkElement>(aligned, "PART_Arrow");
        _ = (kept.Visibility, kept.Opacity).Should().Be((Visibility.Visible, 0));
        _ = Part<Button>(aligned, "PART_Header").IsEnabled.Should().BeFalse("there is nothing to open");
    });

    /// <summary>The words are on the header and not a hole in it, and the actions are not part of it.</summary>
    /// <returns>The asynchronous test.</returns>
    [TestMethod]
    public Task AClickOnTheWordsIsTheHeadersAndAClickOnAnActionIsNot() => EnqueueAsync(async () =>
    {
        var action = new Button { Content = "Reimport" };
        var row = new IssueRow { Message = "Something is wrong", Actions = action, Details = new TextBlock() };
        await LoadTestContentAsync(new Grid { Width = 400, Children = { row } }).ConfigureAwait(true);

        _ = ButtonAt(row, Part<TextBlock>(row, "PART_Message")).Should().BeSameAs(Part<Button>(row, "PART_Header"));
        _ = ButtonAt(row, action).Should().BeSameAs(action);
    });

    [TestMethod]
    public Task AssistiveTechnologyExpandsAndCollapsesTheRow() => EnqueueAsync(async () =>
    {
        var row = new IssueRow { Message = "Something is wrong", Details = new TextBlock() };
        await LoadTestContentAsync(new Grid { Width = 400, Children = { row } }).ConfigureAwait(true);
        var pattern = (IExpandCollapseProvider)FrameworkElementAutomationPeer.CreatePeerForElement(row).GetPattern(PatternInterface.ExpandCollapse);
        _ = pattern.ExpandCollapseState.Should().Be(ExpandCollapseState.Collapsed);

        pattern.Expand();
        _ = (row.IsExpanded, pattern.ExpandCollapseState).Should().Be((true, ExpandCollapseState.Expanded));

        row.Details = null;
        _ = pattern.ExpandCollapseState.Should().Be(ExpandCollapseState.LeafNode, "it has nothing to open");
    });

    /// <summary>The actions of the header and of the items under it make one column, and so do their words.</summary>
    /// <returns>The asynchronous test.</returns>
    [TestMethod]
    public Task ItemsLineUpWithTheHeader() => EnqueueAsync(async () =>
    {
        var (first, second) = (new Button { Content = "Reimport all" }, new Button { Content = "Go" });
        var item = new IssueItem { Message = "chair.fbx", Actions = second, More = new MenuFlyout() };
        var row = new IssueRow { Message = "2 models", Actions = first, Details = item, IsExpanded = true };
        await LoadTestContentAsync(new Grid { Width = 600, Children = { row } }).ConfigureAwait(true);

        _ = (Left(first, row), first.ActualWidth).Should().Be((Left(second, row), second.ActualWidth));
        _ = Left(Part<TextBlock>(row, "PART_Message"), row).Should().Be(Left(Part<TextBlock>(item, "PART_Message"), row));
    });

    [TestMethod]
    public Task AnItemShowsOnlyWhatItHas() => EnqueueAsync(async () =>
    {
        var bare = new IssueItem { Content = "error[S0701]" };
        var full = new IssueItem { Message = "chair.fbx", Caption = "Out of date", More = new MenuFlyout() };
        await LoadTestContentAsync(new StackPanel { Width = 400, Children = { bare, full } }).ConfigureAwait(true);

        string[] parts = ["PART_Message", "PART_Caption", "PART_More"];
        _ = parts.Select(part => Part<FrameworkElement>(bare, part).Visibility).Should().AllBeEquivalentTo(Visibility.Collapsed);
        _ = parts.Select(part => Part<FrameworkElement>(full, part).Visibility).Should().AllBeEquivalentTo(Visibility.Visible);
    });

    [TestMethod]
    public Task ABusyRowShowsItsProgressInsteadOfItsActionsAndDetails() => EnqueueAsync(async () =>
    {
        var row = new IssueRow { Message = "Reimporting", Actions = new Button(), Details = new TextBlock(), IsExpanded = true, IsBusy = true, Progress = 0.5 };
        await LoadTestContentAsync(new Grid { Width = 400, Children = { row } }).ConfigureAwait(true);

        var progress = Part<ProgressBar>(row, "PART_Progress");
        _ = (progress.Visibility, progress.Value / progress.Maximum).Should().Be((Visibility.Visible, 0.5));
        _ = Part<ContentControl>(row, "PART_Actions").Visibility.Should().Be(Visibility.Collapsed);
        _ = Part<ContentControl>(row, "PART_Details").Content.Should().BeNull();

        row.IsBusy = false;

        _ = Part<ContentControl>(row, "PART_Details").Content.Should().BeSameAs(row.Details, "the row is as it was before");
    });

    [TestMethod]
    public Task TheSeverityIsTheIconAndTheAccessibleName() => EnqueueAsync(async () =>
    {
        var rows = Enum.GetValues<FindingSeverity>().Select(static severity => new IssueRow { Severity = severity, Message = "Noted" }).ToArray();
        var panel = new StackPanel { Width = 400 };
        foreach (var row in rows)
        {
            panel.Children.Add(row);
        }

        await LoadTestContentAsync(panel).ConfigureAwait(true);

        var icons = rows.Select(static row => row.FindDescendant<SeverityIcon>()!.FindDescendant<FontIcon>()!).Select(static icon => (icon.Glyph, ((SolidColorBrush)icon.Foreground).Color)).ToArray();
        _ = icons.Should().OnlyHaveUniqueItems("the shape and the colour both say how serious it is");
        _ = AutomationProperties.GetName(rows[^1]).Should().Be("Error: Noted");
    });

    private static double Left(UIElement element, UIElement container) => element.TransformToVisual(container).TransformPoint(default).X;

    // What a click on the middle of an element is given to.
    private static Button? ButtonAt(IssueRow row, FrameworkElement element)
    {
        var middle = element.TransformToVisual(visual: null).TransformPoint(new Point(element.ActualWidth / 2, element.ActualHeight / 2));
        return VisualTreeHelper.FindElementsInHostCoordinates(middle, row).OfType<Button>().FirstOrDefault();
    }

    private static T Part<T>(Control owner, string name)
        where T : FrameworkElement
        => owner.FindDescendant<T>(element => string.Equals(element.Name, name, StringComparison.Ordinal))!;

    // Answers only for content, as the selectors of a real list do.
    private sealed partial class TextSelector(string text) : DataTemplateSelector
    {
        protected override DataTemplate? SelectTemplateCore(object item, DependencyObject container)
            => item is null ? null : (DataTemplate)XamlReader.Load($"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='{text}' /></DataTemplate>");
    }
}
