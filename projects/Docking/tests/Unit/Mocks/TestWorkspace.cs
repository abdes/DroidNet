// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics.CodeAnalysis;
using DroidNet.Docking.Workspace;

namespace DroidNet.Docking.Tests.Mocks;

#pragma warning disable CA2000 // Dispose objects before losing scope

/// <summary>A docker with a document, and short ways to fill it and to read it.</summary>
[ExcludeFromCodeCoverage]
internal sealed class TestWorkspace : IDisposable
{
    public TestWorkspace()
    {
        this.Docker = new Docker(this.Host);
        this.Docker.Dock(this.Docker.CreateDock<CenterDock>(), new Anchor(AnchorPosition.Center));
    }

    public TestDockingHost Host { get; } = new();

    public Docker Docker { get; }

    public Dockable this[string id] => this.Docker.FindDockable(id) ?? throw new InvalidOperationException($"there is no panel `{id}`");

    public void Dispose() => this.Docker.Dispose();

    public Dockable Create(string id)
    {
        var panel = this.Docker.CreateDockable<Dockable>(id);
        panel.PreferredWidth = new Width(300);
        panel.PreferredHeight = new Height(200);
        return panel;
    }

    /// <summary>Shows new panels as the tabs of a new dock.</summary>
    /// <param name="anchor">Where the dock is.</param>
    /// <param name="ids">The panels. The last one shows.</param>
    /// <returns>The dock.</returns>
    public IDock Dock(Anchor anchor, params string[] ids)
    {
        var dock = this.Docker.CreateDock<ToolDock>();
        foreach (var id in ids)
        {
            dock.AdoptDockable(this.Create(id));
        }

        this.Docker.Dock(dock, anchor);
        return dock;
    }

    /// <summary>Shows new panels as the tabs of a new dock at an edge.</summary>
    /// <param name="edge">The edge.</param>
    /// <param name="ids">The panels. The last one shows.</param>
    /// <returns>The dock.</returns>
    public IDock Dock(AnchorPosition edge, params string[] ids) => this.Dock(new Anchor(edge), ids);

    public void Move(Anchor anchor, params string[] ids) => this.Docker.Move(this.Find(ids), anchor);

    public void Move(AnchorPosition edge, params string[] ids) => this.Move(new Anchor(edge), ids);

    public Task<bool> FloatAsync(params string[] ids) => this.Docker.FloatAsync(this.Find(ids));

    /// <summary>
    /// Writes the arrangement in one line: edges from the outermost, `[A B]` for a row, `{A B}` for a column, `A|B` for tabs,
    /// `(A)` for a panel that is away.
    /// </summary>
    /// <returns>The arrangement.</returns>
    public string Describe() => string.Join(' ', this.Docker.DescribeLayout().Edges.Select(edge => $"{edge.Side}:{Write(edge.Content)}"));

    private static string Write(DockingPart part)
        => part.Row is not null
            ? $"[{string.Join(' ', part.Row.Select(Write))}]"
            : part.Column is not null
                ? $"{{{string.Join(' ', part.Column.Select(Write))}}}"
                : string.Join('|', part.Panels!.Select(panel => panel.Away is null ? panel.Id : $"({panel.Id})"));

    private List<IDockable> Find(string[] ids) => ids.Select(id => this[id]).ToList<IDockable>();
}

#pragma warning restore CA2000 // Dispose objects before losing scope
