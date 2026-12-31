// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics.CodeAnalysis;
using Microsoft.UI.Xaml;

namespace DroidNet.Docking.Tests.Mocks;

/// <summary>A host that shows nothing, and only notes what it was asked.</summary>
/// <param name="main">The main host, when this is a floating one.</param>
[ExcludeFromCodeCoverage]
internal sealed class TestDockingHost(TestDockingHost? main = null) : IDockingHost
{
    public event EventHandler<DragEndedEventArgs>? DragEnded;

    public event EventHandler? Closed;

    /// <inheritdoc/>
    public event EventHandler? PlacementChanged;

    public IDockingHost? Main => main;

    public bool CanCreateHost { get; set; } = true;

    public string? Placement { get; set; }

    /// <summary>Gets or sets a value indicating whether making another host fails, although this one says that it can.</summary>
    public bool FailsToCreate { get; set; }

    /// <summary>Gets or sets what making another host waits for.</summary>
    public Task Ready { get; set; } = Task.CompletedTask;

    /// <summary>Gets the hosts that the docker asked for.</summary>
    public List<TestDockingHost> Created { get; } = [];

    public bool IsClosed { get; private set; }

    /// <summary>Gets a value indicating whether people go on in this host once it shows something.</summary>
    public bool IsActivated { get; private init; }

    public void Show(UIElement content)
    {
    }

    public UIElement CreateTabs(IDock dock) => throw new NotSupportedException();

    public async Task<IDockingHost?> CreateHostAsync(string? placement = null, bool activate = true)
    {
        await this.Ready.ConfigureAwait(true);
        if (this.FailsToCreate)
        {
            return null;
        }

        var created = new TestDockingHost(main ?? this) { Placement = placement, IsActivated = activate };
        this.Created.Add(created);
        return created;
    }

    public Task MoveToAsync(string placement)
    {
        this.Placement = placement;
        return Task.CompletedTask;
    }

    public void Close() => this.IsClosed = true;

    /// <summary>Ends a drag that began in this host.</summary>
    /// <param name="end">Where it ends.</param>
    /// <returns>Whether the docker accepted it.</returns>
    public bool Drop(DragEnd end)
    {
        var args = new DragEndedEventArgs(end);
        this.DragEnded?.Invoke(this, args);
        return args.Accepted;
    }

    /// <summary>Moves this host as a person does.</summary>
    /// <param name="placement">Where it is then.</param>
    public void MoveByPerson(string placement)
    {
        this.Placement = placement;
        this.PlacementChanged?.Invoke(this, EventArgs.Empty);
    }

    /// <summary>Closes this host as a person does.</summary>
    public void CloseByPerson()
    {
        this.IsClosed = true;
        this.Closed?.Invoke(this, EventArgs.Empty);
    }
}
