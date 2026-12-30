// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using Microsoft.UI.Xaml.Controls;
using Oxygen.Editor.LivePreview.Session;
using Oxygen.Editor.Output;
using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.Workspace;

/// <content>Provides the banner that explains why the preview is unavailable and offers to recover.</content>
public partial class WorkspaceViewModel
{
    /// <summary>Gets a value indicating whether the engine or the project's content is unavailable.</summary>
    public bool HasContentFailure
        => this.previewSession?.State is PreviewSessionState.EngineUnavailable or PreviewSessionState.ContentUnavailable;

    /// <summary>Gets the failed capability.</summary>
    public string ContentFailureTitle => this.previewSession?.Failure?.Title ?? string.Empty;

    /// <summary>Gets the failure summary displayed beside the recovery action.</summary>
    public string ContentFailureMessage => this.previewSession?.Failure?.Message ?? string.Empty;

    /// <summary>Gets how serious it is: an engine that was told to stop is no failure.</summary>
    public InfoBarSeverity ContentFailureSeverity => this.previewSession?.Failure?.Severity switch
    {
        DiagnosticSeverity.Info => InfoBarSeverity.Informational,
        DiagnosticSeverity.Warning => InfoBarSeverity.Warning,
        _ => InfoBarSeverity.Error,
    };

    /// <summary>Gets what the recovery action does.</summary>
    public string RetryContentLabel
        => this.previewSession?.State is PreviewSessionState.ContentUnavailable ? "Load content again" : "Start engine";

    [RelayCommand]
    private async Task RetryContentAsync()
    {
        if (this.previewSession is { } session)
        {
            _ = await session.RetryAsync().ConfigureAwait(true);
        }
    }

    [RelayCommand]
    private async Task ShowOutputAsync()
    {
        if (this.placement is { } panels)
        {
            _ = await panels.ShowPanelAsync(OutputModule.PanelId).ConfigureAwait(true);
        }
    }

    private void ObservePreviewSession()
    {
        if (this.previewSession is { } session)
        {
            session.PropertyChanged += this.OnPreviewSessionChanged;
        }
    }

    private void UnobservePreviewSession()
    {
        if (this.previewSession is { } session)
        {
            session.PropertyChanged -= this.OnPreviewSessionChanged;
        }
    }

    private void OnPreviewSessionChanged(object? sender, PropertyChangedEventArgs args)
    {
        this.OnPropertyChanged(nameof(this.HasContentFailure));
        this.OnPropertyChanged(nameof(this.ContentFailureTitle));
        this.OnPropertyChanged(nameof(this.ContentFailureMessage));
        this.OnPropertyChanged(nameof(this.ContentFailureSeverity));
        this.OnPropertyChanged(nameof(this.RetryContentLabel));
    }
}
