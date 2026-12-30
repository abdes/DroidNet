// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Globalization;
using CommunityToolkit.Mvvm.ComponentModel;
using Oxygen.Editor.Runtime.Engine;
using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.Viewports;

/// <content>Provides the options and the overlays that the pane shows over its picture.</content>
public partial class ViewportViewModel
{
    /// <summary>The fewest stops a viewing pane takes off its content's exposure.</summary>
    public const double MinExposureCompensation = -4.0;

    /// <summary>The most stops a viewing pane adds to its content's exposure.</summary>
    public const double MaxExposureCompensation = 4.0;

    private const string PerspectiveGestureHint = "Alt+drag orbit · middle-drag pan · Alt+right-drag dolly · wheel zoom · right-drag + WASD fly";
    private const string OrthographicGestureHint = "Middle-drag pan · wheel zoom";

    private static readonly (ViewportViewMode Mode, string Label, string? Description)[] ViewModeValues =
    [
        (ViewportViewMode.Lit, "Lit", "The fully lit scene"),
        (ViewportViewMode.Unlit, "Unlit", "Base color without lighting"),
        (ViewportViewMode.Wireframe, "Wireframe", "Geometry edges only"),
        (ViewportViewMode.LitWireframe, "Lit + wireframe", "Edges over the lit scene"),
        (ViewportViewMode.DirectLighting, "Direct", "Light from scene lights only"),
        (ViewportViewMode.IndirectLighting, "Indirect", "Light from the sky only"),
        (ViewportViewMode.WorldNormals, "World normals", null),
        (ViewportViewMode.Roughness, "Roughness", null),
        (ViewportViewMode.Metalness, "Metalness", null),
        (ViewportViewMode.LinearDepth, "Scene depth", null),
        (ViewportViewMode.ShadowMask, "Shadow mask", null),
        (ViewportViewMode.TextureCoordinates, "Texture coordinates", "U in red, V in green; blue outside 0 to 1"),
        (ViewportViewMode.TangentFrameCheck, "Tangent frame check", "Green where tangent frames follow the UVs"),
    ];

    private bool hasNavigated;

    /// <summary>Gets or sets what the pane renders: the lit scene or one of its diagnostic views.</summary>
    [ObservableProperty]
    [NotifyPropertyChangedFor(nameof(ViewModeLabel))]
    public partial ViewportViewMode ViewMode { get; set; } = ViewportViewMode.Lit;

    /// <summary>Gets or sets what the pane is for, which decides the overlay elements it shows.</summary>
    [ObservableProperty]
    [NotifyPropertyChangedFor(nameof(IsEditing))]
    public partial ViewportProfile Profile { get; set; }

    /// <summary>
    /// Gets a value indicating whether the pane edits its scene: it shows the transform tools, the layouts and maximize,
    /// and a click picks an instance whole.
    /// </summary>
    public bool IsEditing => this.Profile == ViewportProfile.Editing;

    /// <summary>
    /// Gets or sets a value indicating whether a viewing pane lights its content with the preview's sky and sun; hidden,
    /// the content shows by its own lights only.
    /// </summary>
    [ObservableProperty]
    public partial bool ShowPreviewEnvironment { get; set; } = true;

    /// <summary>
    /// Gets or sets the stops a viewing pane adds to its content's fixed exposure, from
    /// <see cref="MinExposureCompensation"/> to <see cref="MaxExposureCompensation"/>.
    /// </summary>
    [ObservableProperty]
    [NotifyPropertyChangedFor(nameof(ExposureCompensationLabel))]
    public partial double ExposureCompensation { get; set; }

    /// <summary>Gets what the exposure control says of <see cref="ExposureCompensation"/>, such as "+1.5 EV".</summary>
    public string ExposureCompensationLabel
        => string.Create(CultureInfo.CurrentCulture, $"{this.ExposureCompensation:+0.0;-0.0;0.0} EV");

    /// <summary>Gets or sets a value indicating whether the pane draws the ground grid.</summary>
    [ObservableProperty]
    public partial bool ShowGrid { get; set; } = true;

    /// <summary>Gets or sets a value indicating whether the pane outlines the selected nodes.</summary>
    [ObservableProperty]
    public partial bool ShowSelectionOutline { get; set; } = true;

    /// <summary>Gets or sets a value indicating whether the pane shows light and camera icons.</summary>
    [ObservableProperty]
    public partial bool ShowIcons { get; set; } = true;

    /// <summary>Gets or sets a value indicating whether the focused pane previews the selected camera in an inset.</summary>
    [ObservableProperty]
    public partial bool ShowCameraPreview { get; set; } = true;

    /// <summary>Gets or sets a value indicating whether the pane shows the frame statistics readout.</summary>
    [ObservableProperty]
    public partial bool ShowStatistics { get; set; }

    /// <summary>Gets the frame statistics readout, refreshed by <see cref="RefreshStatistics"/>.</summary>
    [ObservableProperty]
    public partial string StatisticsText { get; private set; } = string.Empty;

    /// <summary>Gets or sets the scene's current pane arrangement, marked in the layout picker.</summary>
    [ObservableProperty]
    public partial SceneViewLayout CurrentLayout { get; set; } = SceneViewLayout.OnePane;

    /// <summary>Gets the view modes offered by the view mode flyout, in titled groups.</summary>
    public IReadOnlyList<ViewportOptionGroup> ViewModeGroups { get; }

    /// <summary>Gets the pane arrangements offered by the layout picker, in titled groups.</summary>
    public IReadOnlyList<ViewportLayoutGroup> LayoutGroups { get; }

    /// <summary>Gets the label of the view mode button.</summary>
    public string ViewModeLabel
        => ViewModeValues[Math.Max(0, Array.FindIndex(ViewModeValues, value => value.Mode == this.ViewMode))].Label;

    /// <summary>Gets the navigation gestures of the pane's current camera.</summary>
    public string GestureHint => this.SceneCamera is { } camera && !this.IsPilotingSceneCamera
        ? $"Looking through {camera.Name} · pilot it to move it"
        : this.SceneCamera is null && this.CameraType != CameraType.Perspective
            ? OrthographicGestureHint
            : PerspectiveGestureHint;

    /// <summary>
    /// Gets a value indicating whether the navigation hint shows: on the focused pane, until the
    /// user navigates with the current camera.
    /// </summary>
    public bool IsGestureHintVisible => this.IsFocused && !this.hasNavigated;

    /// <summary>Gets or sets the switch to another pane arrangement, requested from the layout picker.</summary>
    public Action<SceneViewLayout>? OnLayoutRequested { get; set; }

    /// <summary>Gets or sets the way to the engine's variables, whose note the focused pane shows, if the editor has one.</summary>
    [ObservableProperty]
    public partial EngineVariablesAccess? EngineVariables { get; set; }

    /// <summary>Gets or sets the source of the scene's node count shown by the statistics readout.</summary>
    public Func<int>? NodeCountProvider { get; set; }

    private ViewportRenderOptions CurrentRenderOptions => new(this.ViewMode, this.ShowGrid, this.ShowSelectionOutline, this.ShowIcons);

    /// <summary>Re-reads the engine frame statistics into <see cref="StatisticsText"/>.</summary>
    internal void RefreshStatistics()
    {
        var parts = new List<string>(3);
        if (this.EngineService.GetFrameStatistics() is { } frame)
        {
            parts.Add(string.Create(CultureInfo.CurrentCulture, $"{frame.FramesPerSecond:0} fps"));
            parts.Add(string.Create(CultureInfo.CurrentCulture, $"{frame.FrameTimeMilliseconds:0.0} ms"));
        }

        if (this.NodeCountProvider?.Invoke() is { } nodes)
        {
            parts.Add(string.Create(CultureInfo.CurrentCulture, $"{nodes:N0} {(nodes == 1 ? "node" : "nodes")}"));
        }

        this.StatisticsText = parts.Count == 0 ? "No frame statistics" : string.Join(" · ", parts);
    }

    /// <summary>Applies the pane's view mode, grid and selection outline to the native view, when it has one.</summary>
    /// <returns>A task that completes when the options have been submitted.</returns>
    internal async Task ApplyCurrentRenderOptionsAsync()
    {
        if (!this.AssignedViewId.IsValid)
        {
            return;
        }

        try
        {
            var accepted = await this.EngineService.SetViewRenderOptionsAsync(this.AssignedViewId, this.CurrentRenderOptions).ConfigureAwait(true);
            if (!accepted)
            {
                this.PublishRuntimeWarning(
                    RuntimeOperationKinds.ViewSetRenderOptions,
                    FailureDomain.RuntimeView,
                    DiagnosticCodes.ViewPrefix + "RENDER_OPTIONS_REJECTED",
                    "View mode was not applied",
                    "The runtime rejected the view mode or grid for this viewport.");
            }
        }
        catch (Exception ex) when (ex is not OperationCanceledException)
        {
            this.PublishRuntimeFailure(
                RuntimeOperationKinds.ViewSetRenderOptions,
                FailureDomain.RuntimeView,
                DiagnosticCodes.ViewPrefix + "RENDER_OPTIONS_FAILED",
                "View mode failed",
                "The runtime could not apply the view mode or grid for this viewport.",
                ex);
        }
    }

    private static ViewportOptionGroup[] BuildViewModeGroups(Func<ViewportViewMode, Task> choose)
    {
        ViewportOption Option(int index)
        {
            var (mode, label, description) = ViewModeValues[index];
            return new ViewportOption(label, description, () => choose(mode));
        }

        return
        [
            new(Title: null, (ViewportOption[])[Option(0), Option(1), Option(2), Option(3)]),
            new("Lighting", (ViewportOption[])[Option(4), Option(5)]),
            new("Buffer visualization", (ViewportOption[])[Option(6), Option(7), Option(8), Option(9), Option(10)]),
            new("Geometry", (ViewportOption[])[Option(11), Option(12)]),
        ];
    }

    private ViewportLayoutGroup[] BuildLayoutGroups()
    {
        ViewportLayoutOption Option(SceneViewLayout layout, string label)
            => new(layout, label, requested => this.OnLayoutRequested?.Invoke(requested));

        ViewportLayoutOption[] twoPanes =
        [
            Option(SceneViewLayout.TwoMainLeft, "Main left"),
            Option(SceneViewLayout.TwoMainRight, "Main right"),
            Option(SceneViewLayout.TwoMainTop, "Main top"),
            Option(SceneViewLayout.TwoMainBottom, "Main bottom"),
        ];
        ViewportLayoutOption[] threePanes =
        [
            Option(SceneViewLayout.ThreeMainLeft, "Main left"),
            Option(SceneViewLayout.ThreeMainRight, "Main right"),
            Option(SceneViewLayout.ThreeMainTop, "Main top"),
            Option(SceneViewLayout.ThreeMainBottom, "Main bottom"),
        ];
        ViewportLayoutOption[] fourPanes =
        [
            Option(SceneViewLayout.FourMainLeft, "Main left"),
            Option(SceneViewLayout.FourMainRight, "Main right"),
            Option(SceneViewLayout.FourMainTop, "Main top"),
            Option(SceneViewLayout.FourMainBottom, "Main bottom"),
        ];
        return
        [
            new("Single and quad", (ViewportLayoutOption[])[Option(SceneViewLayout.OnePane, "One pane"), Option(SceneViewLayout.FourQuad, "Four quadrants")]),
            new("Two panes", twoPanes),
            new("Three panes", threePanes),
            new("Four panes", fourPanes),
        ];
    }

    private Task ApplyViewModeAsync(ViewportViewMode mode)
    {
        this.ViewMode = mode;
        return Task.CompletedTask;
    }

    /// <summary>Hides the navigation hint once the user navigates with the current camera.</summary>
    private void MarkNavigated()
    {
        if (this.hasNavigated)
        {
            return;
        }

        this.hasNavigated = true;
        this.OnPropertyChanged(nameof(this.IsGestureHintVisible));
    }

    /// <summary>Shows the navigation hint again: the pane's camera, and so its gestures, changed.</summary>
    private void ResetGestureHint()
    {
        if (!this.hasNavigated)
        {
            return;
        }

        this.hasNavigated = false;
        this.OnPropertyChanged(nameof(this.IsGestureHintVisible));
    }

    private void UpdateViewModeOptions()
    {
        var index = 0;
        foreach (var option in this.ViewModeGroups.SelectMany(group => group.Options))
        {
            option.IsSelected = ViewModeValues[index++].Mode == this.ViewMode;
        }
    }

    private void UpdateLayoutOptions()
    {
        foreach (var option in this.LayoutGroups.SelectMany(group => group.Options))
        {
            option.IsSelected = option.Layout == this.CurrentLayout;
        }
    }

    partial void OnViewModeChanged(ViewportViewMode value)
    {
        this.UpdateViewModeOptions();
        _ = this.ApplyCurrentRenderOptionsAsync();
        this.RaiseStateChanged();
    }

    partial void OnShowGridChanged(bool value)
    {
        _ = this.ApplyCurrentRenderOptionsAsync();
        this.RaiseStateChanged();
    }

    partial void OnShowSelectionOutlineChanged(bool value)
    {
        _ = this.ApplyCurrentRenderOptionsAsync();
        this.RaiseStateChanged();
    }

    partial void OnShowIconsChanged(bool value)
    {
        _ = this.ApplyCurrentRenderOptionsAsync();
        this.RaiseStateChanged();
    }

    partial void OnShowCameraPreviewChanged(bool value)
    {
        _ = this.RunViewWorkAsync(this.ReconcileInsetCoreAsync);
        this.RaiseStateChanged();
    }

    partial void OnShowStatisticsChanged(bool value)
    {
        if (value)
        {
            this.RefreshStatistics();
        }

        this.RaiseStateChanged();
    }

    partial void OnCurrentLayoutChanged(SceneViewLayout value) => this.UpdateLayoutOptions();
}
