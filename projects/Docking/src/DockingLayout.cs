// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace DroidNet.Docking;

/// <summary>
/// The description of an arrangement: where each panel has its place, and which of them are away from it. It is plain data,
/// which an application can write in the format it likes.
/// </summary>
/// <param name="Edges">The edges that are used, from the outermost to the one next to the document.</param>
/// <param name="Floating">The floating docks.</param>
public sealed record DockingLayout(IReadOnlyList<DockingEdge> Edges, IReadOnlyList<FloatingPanels> Floating)
{
    /// <summary>
    /// Tells whether the arrangement can be restored. One that was read from a file can contradict itself.
    /// </summary>
    /// <returns><see langword="false"/> when a docker would refuse it.</returns>
    public bool CanBeRestored()
    {
        try
        {
            this.Check();
            return true;
        }
        catch (FormatException)
        {
            return false;
        }
    }

    /// <summary>
    /// Gets the panels that are open, docked or floating.
    /// </summary>
    /// <returns>Their identifiers, in the order of the edges.</returns>
    public IReadOnlyList<string> GetOpenPanels()
        => [.. this.Edges.SelectMany(edge => edge.Content.GetPlaces()).Where(place => place.Away is not PanelAbsence.Closed).Select(place => place.Id)];

    /// <summary>
    /// Checks that the description does not contradict itself.
    /// </summary>
    /// <exception cref="FormatException">It does.</exception>
    internal void Check()
    {
        var places = new Dictionary<string, PanelAbsence?>(StringComparer.Ordinal);
        var sides = new HashSet<AnchorPosition>();
        foreach (var edge in this.Edges ?? throw Contradiction("it has no edges"))
        {
            if (edge.Side is AnchorPosition.With or AnchorPosition.Center || !sides.Add(edge.Side))
            {
                throw Contradiction($"it has the edge {edge.Side} twice, or that is no edge");
            }

            CheckPart(edge.Content, places);
        }

        var floating = new HashSet<string>(StringComparer.Ordinal);
        foreach (var dock in this.Floating ?? throw Contradiction("it has no floating docks"))
        {
            if (dock.Panels is not { Count: > 0 })
            {
                throw Contradiction("a floating dock has no panels");
            }

            CheckShown(dock.Shown, dock.Panels.Where(panel => panel.Away is null).Select(panel => panel.Id));
            foreach (var panel in dock.Panels)
            {
                // Its place says that it floats, or that it is closed, and then it was closed here.
                var expected = panel.Away ?? PanelAbsence.Floating;
                if (panel.Away is PanelAbsence.Floating || !places.TryGetValue(panel.Id, out var away) || away != expected || !floating.Add(panel.Id))
                {
                    throw Contradiction($"the panel `{panel.Id}` floats twice, or its place says something else");
                }
            }
        }

        if (places.FirstOrDefault(place => place.Value == PanelAbsence.Floating && !floating.Contains(place.Key)).Key is { } lost)
        {
            throw Contradiction($"the panel `{lost}` floats in no dock");
        }
    }

    private static void CheckPart(DockingPart part, Dictionary<string, PanelAbsence?> places)
    {
        if (part is null || new object?[] { part.Row, part.Column, part.Panels }.Count(kind => kind is not null) != 1)
        {
            throw Contradiction("a part is not exactly one of a row, a column and a dock");
        }

        if (part.Panels is null)
        {
            foreach (var child in part.Row ?? part.Column!)
            {
                CheckPart(child, places);
            }

            return;
        }

        foreach (var panel in part.Panels)
        {
            if (string.IsNullOrEmpty(panel.Id) || !places.TryAdd(panel.Id, panel.Away))
            {
                throw Contradiction($"the panel `{panel.Id}` has two places, or no identifier");
            }
        }

        CheckShown(part.Shown, part.Panels.Where(panel => panel.Away is null).Select(panel => panel.Id));

        try
        {
            _ = new Width(part.Width);
            _ = new Height(part.Height);
        }
        catch (ArgumentException exception)
        {
            throw Contradiction(exception.Message);
        }
    }

    private static void CheckShown(string? shown, IEnumerable<string> panels)
    {
        if (shown is not null && !panels.Contains(shown, StringComparer.Ordinal))
        {
            throw Contradiction($"the panel `{shown}` shows in a dock that it is not in");
        }
    }

    private static FormatException Contradiction(string what) => new($"the docking layout is not valid: {what}");
}
