// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Windows.System;

namespace Oxygen.Editor.Shell.Commands;

/// <summary>The commands the Shell itself contributes.</summary>
public static class ShellCommands
{
    /// <summary>Gets the command that undoes the latest change of the history the user works in.</summary>
    public static CommandDescriptor Undo { get; } = new("Edit.Undo", "Undo")
    {
        Category = "Edit",
        KeyGestures = (CommandKeyGesture[])[new(VirtualKey.Z, VirtualKeyModifiers.Control)],
    };

    /// <summary>Gets the command that redoes the latest undone change of the history the user works in.</summary>
    public static CommandDescriptor Redo { get; } = new("Edit.Redo", "Redo")
    {
        Category = "Edit",
        KeyGestures = (CommandKeyGesture[])[new(VirtualKey.Y, VirtualKeyModifiers.Control), new(VirtualKey.Z, VirtualKeyModifiers.Control | VirtualKeyModifiers.Shift)],
    };

    /// <summary>Gets the command that moves the selection to the clipboard, to be moved where it is pasted.</summary>
    public static CommandDescriptor Cut { get; } = new("Edit.Cut", "Cut")
    {
        Category = "Edit",
        KeyGestures = (CommandKeyGesture[])[new(VirtualKey.X, VirtualKeyModifiers.Control)],
    };

    /// <summary>Gets the command that copies the selection to the clipboard.</summary>
    public static CommandDescriptor Copy { get; } = new("Edit.Copy", "Copy")
    {
        Category = "Edit",
        KeyGestures = (CommandKeyGesture[])[new(VirtualKey.C, VirtualKeyModifiers.Control)],
    };

    /// <summary>Gets the command that pastes the clipboard where the user works.</summary>
    public static CommandDescriptor Paste { get; } = new("Edit.Paste", "Paste")
    {
        Category = "Edit",
        KeyGestures = (CommandKeyGesture[])[new(VirtualKey.V, VirtualKeyModifiers.Control)],
    };

    /// <summary>Gets the command that deletes the selection of the part the user works in.</summary>
    /// <remarks>It has no key: each part keeps its own Delete key until one Delete key serves every part (#86).</remarks>
    public static CommandDescriptor Delete { get; } = new("Edit.Delete", "Delete") { Category = "Edit" };

    /// <summary>
    /// Gets the command that frames the selected nodes in the active viewport of the editor the user works in: a scene's
    /// or a model's.
    /// </summary>
    public static CommandDescriptor FrameSelection { get; } = new("View.FrameSelection", "Frame Selection")
    {
        Category = "View",
        KeyGestures = (CommandKeyGesture[])[new(VirtualKey.F, VirtualKeyModifiers.None) { AfterFocusedPart = true }],
    };

    /// <summary>Gets the command that frames everything the active viewport shows.</summary>
    public static CommandDescriptor FrameAll { get; } = new("View.FrameAll", "Frame All")
    {
        Category = "View",
        KeyGestures = (CommandKeyGesture[])[new(VirtualKey.F, VirtualKeyModifiers.Shift) { AfterFocusedPart = true }],
    };

    /// <summary>Gets the command that shows the window's command palette, and lets it go when it shows.</summary>
    public static CommandDescriptor CommandPalette { get; } = new("View.CommandPalette", "Command Palette")
    {
        Category = "View",
        KeyGestures = (CommandKeyGesture[])[new(VirtualKey.P, VirtualKeyModifiers.Control | VirtualKeyModifiers.Shift) { WorksInText = true }],
    };

    /// <summary>Gets the command that puts the panels of the window where they stand at first.</summary>
    public static CommandDescriptor ResetLayout { get; } = new("View.ResetLayout", "Reset Layout") { Category = "View" };

    /// <summary>Gets every command the Shell contributes.</summary>
    public static IReadOnlyList<CommandDescriptor> All { get; } = (CommandDescriptor[])[Undo, Redo, Cut, Copy, Paste, Delete, FrameSelection, FrameAll, CommandPalette, ResetLayout];
}
