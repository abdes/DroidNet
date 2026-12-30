// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Controls;
using DroidNet.Mvvm.Generators;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Oxygen.Editor.Pickers;
using Oxygen.Editor.Shell.Documents;

namespace Oxygen.Editor.MaterialEditor;

/// <summary>
/// Material editor document view.
/// </summary>
[ViewModel(typeof(MaterialEditorViewModel))]
public sealed partial class MaterialEditorView : IDocumentEditorView
{
    private MaterialEditorViewModel? pickOwner;
    private MaterialEditorViewModel? statusOwner;
    private Flyout? openTextureFlyout;

    /// <summary>
    /// Initializes a new instance of the <see cref="MaterialEditorView"/> class.
    /// </summary>
    public MaterialEditorView()
    {
        this.InitializeComponent();
        this.WhileLoaded(
            () =>
            {
                this.ObserveCookStatus();
                this.ViewModel?.Activate();
            },
            () =>
            {
                this.StopObservingCookStatus();
                this.ViewModel?.Deactivate();
            });
        this.ViewModelChanged += (_, _) =>
        {
            if (this.IsLoaded)
            {
                this.ObserveCookStatus();
            }
        };
    }

    /// <inheritdoc/>
    /// <remarks>An edit in progress in a number box is committed when it was typed, and cancelled otherwise.</remarks>
    public Task DeactivateAsync()
    {
        this.ViewModel?.Deactivate();
        return Task.CompletedTask;
    }

    private void ObserveCookStatus()
    {
        this.StopObservingCookStatus();
        this.statusOwner = this.ViewModel;
        this.statusOwner?.PropertyChanged += this.OnCookStatusChanged;

        _ = VisualStateManager.GoToState(this, this.statusOwner?.CookStatusTone ?? "Neutral", useTransitions: false);
    }

    private void MaterialHeader_SizeChanged(object sender, SizeChangedEventArgs args)
    {
        // Keep the title/status together; move the unchanged actions only when their row is too narrow.
        var actionRow = args.NewSize.Width < 480 ? 1 : 0;
        if (Grid.GetRow(this.MaterialActions) == actionRow)
        {
            return;
        }

        Grid.SetRow(this.MaterialActions, actionRow);
        Grid.SetColumn(this.MaterialActions, actionRow == 0 ? 2 : 0);
        Grid.SetColumnSpan(this.MaterialActions, actionRow == 0 ? 1 : 3);
        Grid.SetColumnSpan(this.MaterialIdentity, actionRow == 0 ? 1 : 2);
        this.MaterialActions.Margin = new Thickness(0, actionRow == 0 ? 0 : 8, 0, 0);
    }

    private void StopObservingCookStatus()
    {
        this.statusOwner?.PropertyChanged -= this.OnCookStatusChanged;
        this.statusOwner = null;
    }

    private void OnCookStatusChanged(object? sender, System.ComponentModel.PropertyChangedEventArgs args)
    {
        if (string.Equals(args.PropertyName, nameof(MaterialEditorViewModel.CookStatusTone), StringComparison.Ordinal))
        {
            _ = VisualStateManager.GoToState(this, this.ViewModel?.CookStatusTone ?? "Neutral", useTransitions: false);
        }
    }

    private void NumberEditStarted(object? sender, NumberBoxEditSessionEventArgs args)
    {
        if (sender is FrameworkElement { Tag: string field })
        {
            this.ViewModel?.BeginEditSession(field, args.InteractionKind);
        }
    }

    private void NumberEditCompleted(object? sender, NumberBoxEditSessionEventArgs args)
        => this.ViewModel?.CompleteEditSession(args);

    private void ColorEditStarted(object? sender, ColorBoxEditSessionEventArgs args)
    {
        if (this.ViewModel is not { } model)
        {
            return;
        }

        var field = (sender as FrameworkElement)?.Tag as string ?? "BaseColor";
        if (args.Channel is { } channel)
        {
            model.BeginEditSession(field + ColorBox.ChannelName(channel), args.InteractionKind);
            return;
        }

        // A pick belongs to the document it began on; a later document never receives its colors or its end.
        this.pickOwner = model;
        model.BeginEditSession(string.Equals(field, "BaseColor", StringComparison.Ordinal) ? "Base color" : field, args.InteractionKind);
    }

    private void VectorEditStarted(object? sender, VectorBoxEditSessionEventArgs args)
    {
        if (sender is FrameworkElement { Tag: string field })
        {
            this.ViewModel?.BeginEditSession(field, args.InteractionKind);
        }
    }

    private void VectorEditCompleted(object? sender, VectorBoxEditSessionEventArgs args)
        => this.ViewModel?.CompleteEditSession(new NumberBoxEditSessionEventArgs(args.InteractionKind, args.CompletionKind, args.InputText));

    private void OnGridColorPicked(object? sender, ColorBoxColorPickedEventArgs args)
    {
        args.Handled = true;
        if (sender is FrameworkElement { DataContext: MaterialGridColor color } && this.pickOwner is { } owner && ReferenceEquals(owner, this.ViewModel))
        {
            color.Set(args.Color);
        }
    }

    private void ColorEditCompleted(object? sender, ColorBoxEditSessionEventArgs args)
    {
        if (args.Channel is not null)
        {
            this.ViewModel?.CompleteEditSession(new NumberBoxEditSessionEventArgs(args.InteractionKind, args.CompletionKind, args.InputText));
            return;
        }

        var owner = this.pickOwner;
        this.pickOwner = null;
        if (owner is not null && ReferenceEquals(owner, this.ViewModel))
        {
            owner.EndEditSession(args.CompletionKind ?? NumberBoxEditCompletionKind.Commit);
        }
    }

    private void OnBaseColorPicked(object? sender, ColorBoxColorPickedEventArgs args)
    {
        args.Handled = true;
        if (this.pickOwner is { } owner && ReferenceEquals(owner, this.ViewModel))
        {
            owner.SetBaseColor(args.Color);
        }
    }

    private void OnTextureFlyoutOpening(object? sender, object args)
    {
        _ = args;
        if (sender is Flyout { Target.DataContext: MaterialTextureChannel } flyout)
        {
            this.openTextureFlyout = flyout;
        }
    }

    private void OnTextureChoiceInvoked(object? sender, AssetChoice choice)
    {
        if (sender is FrameworkElement { DataContext: MaterialTextureChannel channel })
        {
            channel.SelectedTexture = choice.Asset;
            this.openTextureFlyout?.Hide();
            this.openTextureFlyout = null;
        }
    }
}
