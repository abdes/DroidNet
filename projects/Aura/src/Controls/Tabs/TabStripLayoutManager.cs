// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;

namespace DroidNet.Aura.Controls;

/// <summary>
///     Implementation of the TabStrip layout manager.
/// </summary>
public partial class TabStripLayoutManager : ITabStripLayoutManager
{
    private const double RoundingError = 1e-6;

    private ILogger logger = NullLogger<TabStripLayoutManager>.Instance;

    /// <summary>
    /// Gets or sets the logger factory used to create the logger for this layout manager.
    /// Setting this property will reset the internal logger to one created from the provided factory.
    /// </summary>
    public ILoggerFactory? LoggerFactory
    {
        get;
        set
        {
            field = value;
            this.logger = field?.CreateLogger<TabStripLayoutManager>() ?? NullLogger<TabStripLayoutManager>.Instance;
        }
    }

    /// <inheritdoc />
    public double MaxItemWidth { get; set; }

    /// <inheritdoc />
    public double PreferredItemWidth { get; set; }

    /// <inheritdoc />
    public TabWidthPolicy Policy { get; set; }

    /// <inheritdoc />
    public TabOverflow Overflow { get; set; }

    /// <inheritdoc />
    public LayoutResult ComputeLayout(LayoutRequest request)
    {
        var effectivePreferred = this.PreferredItemWidth > this.MaxItemWidth ? this.MaxItemWidth : this.PreferredItemWidth;

        return this.Policy switch
        {
            TabWidthPolicy.Auto => this.ComputeAuto(request),
            TabWidthPolicy.Equal => this.ComputeEqual(request, effectivePreferred),
            TabWidthPolicy.Compact => this.ComputeCompact(request),
            _ => throw new InvalidOperationException($"Unsupported TabWidthPolicy: {this.Policy}"),
        };
    }

    private LayoutResult ComputeAuto(LayoutRequest request)
    {
        var outputs = new List<LayoutPerItemOutput>();
        double sumPinned = 0;
        double sumRegular = 0;

        foreach (var item in request.Items)
        {
            var minEffective = Math.Min(item.MinWidth, this.MaxItemWidth);
            var width = Math.Max(minEffective, Math.Min(this.MaxItemWidth, item.DesiredWidth));

            outputs.Add(new LayoutPerItemOutput(item.Index, width, item.IsPinned));

            if (item.IsPinned)
            {
                sumPinned += width;
            }
            else
            {
                sumRegular += width;
            }
        }

        var needsScrolling = sumRegular > request.AvailableWidth;
        return new LayoutResult(outputs, sumPinned, sumRegular, needsScrolling);
    }

    private LayoutResult ComputeEqual(LayoutRequest request, double effectivePreferred)
    {
        var outputs = new List<LayoutPerItemOutput>();
        double sumPinned = 0;
        double sumRegular = 0;

        foreach (var item in request.Items)
        {
            var minEffective = Math.Min(item.MinWidth, this.MaxItemWidth);
            var width = Math.Max(minEffective, Math.Min(this.MaxItemWidth, effectivePreferred));

            outputs.Add(new LayoutPerItemOutput(item.Index, width, item.IsPinned));

            if (item.IsPinned)
            {
                sumPinned += width;
            }
            else
            {
                sumRegular += width;
            }
        }

        var needsScrolling = sumRegular > request.AvailableWidth;
        return new LayoutResult(outputs, sumPinned, sumRegular, needsScrolling);
    }

    private LayoutResult ComputeCompact(LayoutRequest request)
    {
        var outputs = new List<LayoutPerItemOutput>();
        double sumPinned = 0;

        // First, compute pinned widths (Auto)
        var pinnedItems = request.Items.Where(i => i.IsPinned).ToList();
        var regularItems = request.Items.Where(i => !i.IsPinned).ToList();
        this.LogComputeCompact(request.AvailableWidth, pinnedItems.Count, regularItems.Count);

        foreach (var item in pinnedItems)
        {
            var minEffective = Math.Min(item.MinWidth, this.MaxItemWidth);
            var width = Math.Max(minEffective, Math.Min(this.MaxItemWidth, item.DesiredWidth));
            outputs.Add(new LayoutPerItemOutput(item.Index, width, IsPinned: true));
            sumPinned += width;
            this.LogPinnedItem(item.Index, minEffective, item.DesiredWidth, width);
        }

        // Now, compute regular widths
        var (regularOutputs, sumRegular, needsScrolling)
            = this.Overflow == TabOverflow.List
                ? this.ComputeListed(regularItems, request)
                : this.ComputeCompactRegular(regularItems, request.AvailableWidth);
        outputs.AddRange(regularOutputs);

        this.LogComputeCompactResult(sumPinned, sumRegular, needsScrolling);

        return new LayoutResult(outputs, sumPinned, sumRegular, needsScrolling);
    }

    private (List<LayoutPerItemOutput> Outputs, double Sum, bool NeedsScrolling) ComputeCompactRegular(
        List<LayoutPerItemInput> regularItems, double availableWidth)
    {
        // Orchestrates measurement, optional fast-path assignment, and iterative shrinking.
        var outputs = new List<LayoutPerItemOutput>();

        this.LogComputeCompactRegularStart(availableWidth, regularItems.Count);

        this.BuildDesiredAndMinWidths(regularItems, out var desiredWidths, out var minWidths);

        if (this.TryAssignIfFits(desiredWidths, availableWidth, regularItems, outputs, out var sumDesired))
        {
            return (outputs, sumDesired, false);
        }

        var (currentWidths, finalSum) = this.ShrinkToFit(desiredWidths, minWidths, availableWidth, regularItems);

        // Widths that were divided can add up to a trace more than there is.
        var needsScrolling = finalSum > availableWidth + RoundingError;

        for (var i = 0; i < regularItems.Count; i++)
        {
            var isCompact = currentWidths[i] < desiredWidths[i];
            outputs.Add(new LayoutPerItemOutput(regularItems[i].Index, currentWidths[i], IsPinned: false));
            this.LogFinalAssign(regularItems[i].Index, currentWidths[i], isCompact);
        }

        return (outputs, finalSum, needsScrolling);
    }

    // The last tabs go to the list first, and the selected one never does. The others stay in their order.
    private (List<LayoutPerItemOutput> Outputs, double Sum, bool NeedsScrolling) ComputeListed(List<LayoutPerItemInput> items, LayoutRequest request)
    {
        this.BuildDesiredAndMinWidths(items, out var desired, out var least);
        for (var i = 0; i < items.Count; i++)
        {
            least[i] = items[i].IsSelected ? desired[i] : Math.Min(least[i], desired[i]);
        }

        var available = request.AvailableWidth;
        var shown = Enumerable.Range(0, items.Count).ToList();
        while (shown.Count > 1 && shown.Sum(i => least[i]) > available + RoundingError)
        {
            var last = shown.FindLastIndex(i => !items[i].IsSelected);
            if (last == -1)
            {
                break;
            }

            shown.RemoveAt(last);
            available = request.AvailableWidth - request.ListButtonWidth;
        }

        var shownItems = shown.ConvertAll(i => items[i]);
        var widths = shown.ConvertAll(i => desired[i]);
        var deficit = this.ShrinkWidest(widths, shown.ConvertAll(i => least[i]), widths.Sum() - available, shownItems, areSelected: false);

        // Without room for one whole name, that name gets what there is.
        var nothing = shown.ConvertAll(_ => 0.0);
        deficit = this.ShrinkWidest(widths, nothing, deficit, shownItems, areSelected: true);
        _ = this.ShrinkWidest(widths, nothing, deficit, shownItems, areSelected: false);

        var outputs = items.Select((item, i) => shown.IndexOf(i) is var place and not -1
            ? new LayoutPerItemOutput(item.Index, widths[place], IsPinned: false)
            : new LayoutPerItemOutput(item.Index, 0, IsPinned: false, IsListed: true));
        return (outputs.ToList(), widths.Sum(), false);
    }

    private void BuildDesiredAndMinWidths(List<LayoutPerItemInput> regularItems, out List<double> desiredWidths, out List<double> minWidths)
    {
        desiredWidths = new List<double>(regularItems.Count);
        minWidths = new List<double>(regularItems.Count);

        for (var i = 0; i < regularItems.Count; i++)
        {
            var item = regularItems[i];
            var minEffective = Math.Min(item.MinWidth, this.MaxItemWidth);
            var desired = Math.Max(minEffective, Math.Min(this.MaxItemWidth, item.DesiredWidth));
            desiredWidths.Add(desired);
            minWidths.Add(minEffective);
            this.LogRegularItemDesired(item.Index, minEffective, item.DesiredWidth, desired);
        }
    }

    private bool TryAssignIfFits(List<double> desiredWidths, double availableWidth, List<LayoutPerItemInput> regularItems, List<LayoutPerItemOutput> outputs, out double sumDesired)
    {
        sumDesired = desiredWidths.Sum();
        this.LogComputeCompactRegularSumDesired(sumDesired);

        if (sumDesired <= availableWidth)
        {
            this.LogAllItemsFit();
            for (var i = 0; i < regularItems.Count; i++)
            {
                outputs.Add(new LayoutPerItemOutput(regularItems[i].Index, desiredWidths[i], IsPinned: false));
                this.LogAssignItem(regularItems[i].Index, desiredWidths[i]);
            }

            return true;
        }

        return false;
    }

    // The selected tab is the one that people look for, so it gives up its width last.
    private (List<double> CurrentWidths, double FinalSum) ShrinkToFit(List<double> desiredWidths, List<double> minWidths, double availableWidth, List<LayoutPerItemInput> regularItems)
    {
        var currentWidths = new List<double>(desiredWidths);
        var deficit = desiredWidths.Sum() - availableWidth;
        this.LogShrinkingNeeded(deficit);

        deficit = this.ShrinkWidest(currentWidths, minWidths, deficit, regularItems, areSelected: false);
        _ = this.ShrinkWidest(currentWidths, minWidths, deficit, regularItems, areSelected: true);

        return (currentWidths, currentWidths.Sum());
    }

    // Takes from the widest tabs until they are as narrow as the next ones, and then from all of these. A short name stays whole
    // as long as a longer one can give. Returns what is still missing.
    private double ShrinkWidest(List<double> widths, List<double> minWidths, double deficit, List<LayoutPerItemInput> items, bool areSelected)
    {
        var shrinkable = Enumerable.Range(0, items.Count).Where(i => items[i].IsSelected == areSelected && widths[i] > minWidths[i]).ToList();
        while (deficit > 0 && shrinkable.Count > 0)
        {
            var widest = shrinkable.Max(i => widths[i]);
            var group = shrinkable.Where(i => widths[i] >= widest).ToList();
            var next = shrinkable.Where(i => widths[i] < widest).Select(i => widths[i]).DefaultIfEmpty(0).Max();
            var limit = Math.Max(next, group.Max(i => minWidths[i]));

            var evenWidth = widest - (deficit / group.Count);
            var newWidth = Math.Max(limit, evenWidth);
            foreach (var i in group)
            {
                this.LogShrinkStep(items[i].Index, widths[i], widest - newWidth, evenWidth, newWidth);
                widths[i] = newWidth;
            }

            deficit = evenWidth >= limit ? 0 : deficit - ((widest - newWidth) * group.Count);
            _ = shrinkable.RemoveAll(i => widths[i] <= minWidths[i]);
            this.LogAfterShrink(widths.Sum(), deficit, shrinkable.Count);
        }

        return deficit;
    }
}
