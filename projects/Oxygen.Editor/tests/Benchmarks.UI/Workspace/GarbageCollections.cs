// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Collections.Concurrent;
using System.Diagnostics.Tracing;
using System.Globalization;

namespace Oxygen.Editor.Benchmarks.UI.Tests.Workspace;

/// <summary>Records why the runtime collects garbage, which it tells only in its events.</summary>
internal sealed partial class GarbageCollections : EventListener
{
    private const EventKeywords CollectionKeyword = (EventKeywords)0x1;

    // The reasons in the order of the runtime, which has no public type for them.
    private static readonly string[] Reasons =
    [
        "small objects", "asked for", "low memory", "empty", "large objects", "no room for small objects", "no room for large objects",
        "asked for, when useful", "stress", "low memory, blocking", "asked for, compacting",
    ];

    private readonly ConcurrentDictionary<long, string> collections = new();

    /// <summary>Describes the collections after one and up to another, as <see cref="GC.CollectionCount(int)"/> counts them.</summary>
    /// <param name="after">The number of collections before.</param>
    /// <param name="last">The number of collections at the end.</param>
    /// <returns>The generation, the kind and the reason of each.</returns>
    public string Describe(int after, int last)
        => string.Join("; ", Enumerable.Range(after + 1, last - after).Select(index => this.collections.GetValueOrDefault(index, "not told")));

    /// <inheritdoc/>
    protected override void OnEventSourceCreated(EventSource eventSource)
    {
        if (string.Equals(eventSource.Name, "Microsoft-Windows-DotNETRuntime", StringComparison.Ordinal))
        {
            this.EnableEvents(eventSource, EventLevel.Informational, CollectionKeyword);
        }
    }

    /// <inheritdoc/>
    protected override void OnEventWritten(EventWrittenEventArgs eventData)
    {
        if (eventData.EventName?.StartsWith("GCStart", StringComparison.Ordinal) != true)
        {
            return;
        }

        var reason = Read("Reason");
        var kind = Read("Type") switch { 0 => "blocking", 1 => "background", _ => "during a background one" };
        this.collections[Read("Count")] = string.Create(
            CultureInfo.InvariantCulture,
            $"generation {Read("Depth")}, {kind}, {(reason < Reasons.Length ? Reasons[reason] : "another reason")}");

        long Read(string name) => Convert.ToInt64(eventData.Payload![eventData.PayloadNames!.IndexOf(name)], CultureInfo.InvariantCulture);
    }
}
