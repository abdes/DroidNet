// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Globalization;
using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using Oxygen.Editor.Controls.PropertyEditors;
using Oxygen.Editor.Runtime.RemoteControl;
using Oxygen.Editor.World;
using Oxygen.Managed.Core;

namespace Oxygen.Editor.Console.Variables;

/// <summary>A variable of an engine as a property: what it is for, its value, and whether somebody has changed it.</summary>
/// <remarks>
/// A change goes to the engine at once. While one is on its way, the last value that was asked for shows, and only the last
/// one is sent after it; then the value that the engine has shows, which may be another one.
/// </remarks>
internal sealed partial class EngineVariableCard : ObservableObject
{
    // The least number of decimals that a number shows, and the most that a mask has.
    private const int Decimals = 3;
    private const int MostDecimals = 8;

    private readonly Func<string, string, Task<string?>> set;
    private string? asked;
    private bool isSending;

    /// <summary>Initializes a new instance of the <see cref="EngineVariableCard"/> class.</summary>
    /// <param name="variable">The variable.</param>
    /// <param name="isChanged">Whether it counts as changed.</param>
    /// <param name="set">Sets a variable by its name, and gives the engine's error, if there is one.</param>
    public EngineVariableCard(EngineVariable variable, bool isChanged, Func<string, string, Task<string?>> set)
    {
        this.Variable = variable;
        this.IsChanged = isChanged;
        this.set = set;
        var parts = variable.Name.Split('.');
        this.Label = WordsOf(parts[^1]);
        this.Heading = string.Join(" · ", parts.Skip(1).SkipLast(1).Select(WordsOf));
        this.Unit = variable.Unit.Length == 0 ? null : SceneUnits.Find(variable.Unit) ?? new PropertyUnit(variable.Unit, variable.Unit, variable.Unit);
        this.Mask = MaskOf(variable);
    }

    /// <summary>Gets the variable, as the engine has told it last.</summary>
    public EngineVariable Variable { get; private set; }

    /// <summary>Gets a value indicating whether it counts as changed.</summary>
    public bool IsChanged { get; private set; }

    /// <summary>Gets the name on the card: the last part of the variable's name, in words.</summary>
    public string Label { get; }

    /// <summary>Gets the heading over the card: the parts between the domain and the last one, in words; empty without any.</summary>
    public string Heading { get; }

    /// <summary>Gets the unit of a number, if it has one.</summary>
    public PropertyUnit? Unit { get; }

    /// <summary>Gets how a number is written.</summary>
    public string Mask { get; }

    /// <summary>Gets the least a number can be.</summary>
    public double Minimum => this.Variable.Minimum ?? double.NegativeInfinity;

    /// <summary>Gets the most a number can be.</summary>
    public double Maximum => this.Variable.Maximum ?? double.PositiveInfinity;

    /// <summary>Gets a value indicating whether an author can set the variable.</summary>
    public bool CanChange => !this.Variable.IsReadOnly;

    /// <summary>Gets what the tooltip tells: what the variable is for, the name to type, the default, the limits, and when a new value applies.</summary>
    public string Description
        => string.Join(
            '\n',
            new[]
            {
                this.Variable.Help,
                this.Variable.Name,
                $"Default {this.Describe(this.Variable.Default)}",
                this.Variable.Limits,
                this.Variable.NeedsRestart ? "Used after a restart" : string.Empty,
                this.Variable.IsKept ? string.Empty : "Not kept for the next start",
            }.Where(static text => text.Length > 0));

    /// <summary>Gets the mark of a changed variable.</summary>
    public OverrideState OverrideState => this.IsChanged ? OverrideState.Full : OverrideState.None;

    /// <summary>Gets what the reset does.</summary>
    public string ResetToolTip => $"Reset to {this.Describe(this.Variable.Default)}";

    /// <summary>Gets or sets the value of a variable that is on or off.</summary>
    public bool? IsOn
    {
        get => string.Equals(this.Shown, "true", StringComparison.Ordinal);
        set => this.Send(value == true ? "true" : "false");
    }

    /// <summary>Gets or sets the value of a number.</summary>
    public double Number
    {
        get => double.TryParse(this.Shown, CultureInfo.InvariantCulture, out var number) ? number : 0;
        set => this.SendNumber(value);
    }

    /// <summary>Gets or sets the value of a text, or the chosen one of several.</summary>
    public string? Text
    {
        get => this.Shown;
        set => this.Send(value);
    }

    /// <summary>Gets the engine's error about the last value, in its own words; empty without one.</summary>
    [ObservableProperty]
    [NotifyPropertyChangedFor(nameof(HasError))]
    public partial string Error { get; private set; } = string.Empty;

    /// <summary>Gets a value indicating whether the engine did not take the last value.</summary>
    public bool HasError => this.Error.Length > 0;

    private string Shown => this.asked ?? this.Variable.LatestValue;

    /// <summary>Takes what the engine tells of the variable now.</summary>
    /// <param name="variable">The variable.</param>
    /// <param name="isChanged">Whether it counts as changed.</param>
    public void Update(EngineVariable variable, bool isChanged)
    {
        if (ReferenceEquals(variable, this.Variable) && isChanged == this.IsChanged)
        {
            return;
        }

        this.Variable = variable;
        this.IsChanged = isChanged;
        this.ShowAll();
    }

    /// <summary>Tells whether the variable has to do with what somebody looks for.</summary>
    /// <param name="search">A part of its name, or of what it is for.</param>
    /// <returns><see langword="true"/> when it has.</returns>
    public bool Matches(string search)
        => this.Variable.Name.Contains(search, StringComparison.OrdinalIgnoreCase)
            || this.Label.Contains(search, StringComparison.OrdinalIgnoreCase)
            || this.Variable.Help.Contains(search, StringComparison.OrdinalIgnoreCase);

    // The first letter large, and spaces for underscores.
    private static string WordsOf(string part)
        => part.Length == 0 ? part : string.Concat(part[..1].ToUpperInvariant(), part[1..].Replace('_', ' '));

    // A whole number has no decimals; another one has those that its default and its limits need.
    private static string MaskOf(EngineVariable variable)
    {
        if (variable.Kind == EngineVariableKind.WholeNumber)
        {
            return "~.";
        }

        var needed = new[] { NumberOf(variable.Default), variable.Minimum ?? 0, variable.Maximum ?? 0 }.Max(DecimalsOf);
        return "~." + new string('#', Math.Clamp(needed, Decimals, MostDecimals));
    }

    private static double NumberOf(string text) => double.TryParse(text, CultureInfo.InvariantCulture, out var number) ? number : 0;

    private static int DecimalsOf(double number)
    {
        var text = number.ToString("0.###############", CultureInfo.InvariantCulture);
        var point = text.IndexOf('.', StringComparison.Ordinal);
        return point < 0 ? 0 : text.Length - point - 1;
    }

    /// <summary>Gives the variable its default.</summary>
    /// <returns>A task that completes when the engine has it.</returns>
    [RelayCommand(AllowConcurrentExecutions = true)]
    private Task ResetAsync() => this.SendAsync(this.Variable.Default);

    // A value as the card shows it, for a sentence.
    private string Describe(string value) => this.Variable.Kind switch
    {
        EngineVariableKind.OnOff => string.Equals(value, "true", StringComparison.Ordinal) ? "on" : "off",
        EngineVariableKind.WholeNumber or EngineVariableKind.Number
            => $"{NumberOf(value).ToString("0.########", CultureInfo.CurrentCulture)} {this.Unit?.Abbreviation}".TrimEnd(),
        _ => value.Length == 0 ? "nothing" : value,
    };

    private void SendNumber(double value)
    {
        var isWhole = this.Variable.Kind == EngineVariableKind.WholeNumber;
        var wanted = isWhole ? Math.Round(value) : value;
        if (double.IsFinite(wanted) && !wanted.Equals(this.Number))
        {
            this.Send(wanted.ToString(isWhole ? "0" : "R", CultureInfo.InvariantCulture));
        }
        else if (!value.Equals(this.Number))
        {
            this.ShowAll();
        }
    }

    // A list that is filled again has nothing chosen for a moment, which nobody asked for.
    private void Send(string? value)
    {
        if (value is not null && !string.Equals(value, this.Shown, StringComparison.Ordinal))
        {
            _ = this.SendAsync(value);
        }
    }

    private async Task SendAsync(string value)
    {
        this.asked = value;
        if (this.isSending)
        {
            return;
        }

        this.isSending = true;
        string? error;
        string sent;
        do
        {
            sent = this.asked;
            error = await this.set(this.Variable.Name, sent).ConfigureAwait(true);
        }
        while (!string.Equals(sent, this.asked, StringComparison.Ordinal));

        this.isSending = false;
        this.asked = null;
        this.Error = error ?? string.Empty;
        this.ShowAll();
    }

    // Also what has not changed: a control that shows a value the engine did not take has to go back.
    private void ShowAll() => this.OnPropertyChanged(string.Empty);
}
