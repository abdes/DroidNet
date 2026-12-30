// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Collections.ObjectModel;
using System.Collections.Specialized;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using Oxygen.Editor.LivePreview.Consoles;

namespace Oxygen.Editor.SceneEditor;

/// <summary>
/// The ring that turns in the scene toolbar while a line typed for an engine runs. A click on it tells what runs and
/// where, and can call it off. While nothing runs, it is not there.
/// </summary>
public sealed partial class RunningLinesButton : UserControl
{
    /// <summary>Identifies the <see cref="Lines"/> dependency property.</summary>
    public static readonly DependencyProperty LinesProperty = DependencyProperty.Register(
        nameof(Lines),
        typeof(ReadOnlyObservableCollection<RunningEngineLine>),
        typeof(RunningLinesButton),
        new PropertyMetadata(defaultValue: null, static (sender, _) => ((RunningLinesButton)sender).Observe()));

    private INotifyCollectionChanged? observed;

    /// <summary>Initializes a new instance of the <see cref="RunningLinesButton"/> class.</summary>
    public RunningLinesButton()
    {
        this.InitializeComponent();
        this.Loaded += (_, _) => this.Observe();
        this.Unloaded += (_, _) => this.StopObserving();
    }

    /// <summary>Gets or sets the lines that run.</summary>
    public ReadOnlyObservableCollection<RunningEngineLine>? Lines
    {
        get => (ReadOnlyObservableCollection<RunningEngineLine>?)this.GetValue(LinesProperty);
        set => this.SetValue(LinesProperty, value);
    }

    /// <summary>Tells where a line runs.</summary>
    /// <param name="target">The engine it runs in.</param>
    /// <returns>The text.</returns>
    public static string PlaceOf(EngineTarget target) => target == EngineTarget.Game ? "in the game" : "in the editor's engine";

    // The lines outlive the toolbar, so they are followed only while it shows.
    private void Observe()
    {
        this.StopObserving();
        if (this.IsLoaded)
        {
            this.observed = this.Lines;
            this.observed?.CollectionChanged += this.OnLinesChanged;
        }

        this.LineList.ItemsSource = this.Lines;
        this.ShowLines();
    }

    private void StopObserving()
    {
        this.observed?.CollectionChanged -= this.OnLinesChanged;
        this.observed = null;
    }

    private void OnLinesChanged(object? sender, NotifyCollectionChangedEventArgs args) => this.ShowLines();

    private void ShowLines()
    {
        var isRunning = this.Lines is { Count: > 0 };
        this.Visibility = isRunning ? Visibility.Visible : Visibility.Collapsed;
        this.Progress.IsActive = isRunning;
        if (!isRunning)
        {
            this.LinesFlyout.Hide();
            return;
        }

        var what = this.Lines!.Count == 1 ? $"{this.Lines[0].Running.Line} is running" : $"{this.Lines.Count} lines are running";
        AutomationProperties.SetName(this.Ring, what);
        ToolTipService.SetToolTip(this.Ring, what);
    }
}
