// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using Oxygen.Editor.ContentPipeline.Import;
using Oxygen.Managed.Core;

namespace Oxygen.Editor.Problems.Rows;

/// <summary>One model that needs to be imported again.</summary>
public sealed partial class ModelToReimport : ObservableObject
{
    private readonly Func<ModelToReimport, Task> reimport;
    private readonly Func<ModelToReimport, Task> show;

    /// <summary>Initializes a new instance of the <see cref="ModelToReimport"/> class.</summary>
    /// <param name="model">The model's identity.</param>
    /// <param name="reimport">Imports the model again.</param>
    /// <param name="show">Shows the model in the Content Explorer.</param>
    public ModelToReimport(AssetPath model, Func<ModelToReimport, Task> reimport, Func<ModelToReimport, Task> show)
    {
        ArgumentNullException.ThrowIfNull(model);
        this.Model = model;
        this.reimport = reimport;
        this.show = show;
    }

    /// <summary>Gets the model's identity.</summary>
    public AssetPath Model { get; }

    /// <summary>Gets the model's name.</summary>
    public string Name => this.Model.Name;

    /// <summary>Gets why the model's import record cannot be read; null when it can.</summary>
    [ObservableProperty]
    [NotifyPropertyChangedFor(nameof(Caption), nameof(KeepsSettings))]
    public partial UnreadableModelRecordProblem? Unreadable { get; private set; }

    /// <summary>Gets why the last reimport failed; null when it did not.</summary>
    [ObservableProperty]
    [NotifyPropertyChangedFor(nameof(Caption), nameof(HasFailed))]
    public partial ModelReimportFailedProblem? Failure { get; private set; }

    /// <summary>Gets a value indicating whether the last reimport failed.</summary>
    public bool HasFailed => this.Failure is not null;

    /// <summary>Gets a value indicating whether importing the model again keeps every setting the user chose.</summary>
    public bool KeepsSettings => this.Unreadable is null || this.Unreadable.Record.KeepsUserChoices;

    /// <summary>Gets why the model needs to be imported again.</summary>
    public string Caption => this.Failure?.Reason ?? this.Unreadable?.Record.Reason ?? string.Empty;

    /// <summary>Takes what is known of the model now.</summary>
    /// <param name="unreadable">Why its record cannot be read, if it cannot.</param>
    /// <param name="failure">Why its last reimport failed, if it did.</param>
    internal void Update(UnreadableModelRecordProblem? unreadable, ModelReimportFailedProblem? failure)
    {
        this.Unreadable = unreadable;
        this.Failure = failure;
    }

    [RelayCommand]
    private Task ReimportAsync() => this.reimport(this);

    [RelayCommand]
    private Task ShowAsync() => this.show(this);
}
