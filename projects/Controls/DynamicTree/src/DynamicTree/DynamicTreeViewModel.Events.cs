// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace DroidNet.Controls;

/// <summary>
///     Represents the ViewModel for a dynamic tree control, providing functionality for managing
///     hierarchical data structures, including selection, expansion, and manipulation of tree items.
/// </summary>
public abstract partial class DynamicTreeViewModel
{
    /// <summary>
    ///     Fires before an item is removed from the dynamic tree.
    /// </summary>
    /// <remarks>
    ///     It is important to subscribe to this event at least from the derived concrete ViewModel to
    ///     do the actions necessary to update the underlying model objects when the item is being
    ///     removed from the tree. If the removal needs to be aborted and no changes should be made to
    ///     the tree, the <see cref="TreeItemBeingRemovedEventArgs.Proceed" /> property should be set to
    ///     <see langword="false" />.
    /// </remarks>
    public event EventHandler<TreeItemBeingRemovedEventArgs>? ItemBeingRemoved;

    /// <summary>
    ///     Fires when an item is removed from the dynamic tree.
    /// </summary>
    /// <remarks>
    ///     The <see cref="TreeItemRemovedEventArgs.RelativeIndex"/> value is a child index in the parent's children
    ///     collection (<see cref="ITreeItem.Children"/>) immediately before removal.
    ///     It is not an index into <see cref="DynamicTreeViewModel.ShownItems"/>.
    /// </remarks>
    public event EventHandler<TreeItemRemovedEventArgs>? ItemRemoved;

    /// <summary>
    ///     Fires before an item is added from the dynamic tree.
    /// </summary>
    /// <remarks>
    ///     It is important to subscribe to this event at least from the derived concrete ViewModel to
    ///     do the actions necessary to update the underlying model objects when the item is being added
    ///     to the tree. If the addition needs to be aborted and no changes should be made to the tree,
    ///     the <see cref="TreeItemBeingAddedEventArgs.Proceed" /> property should be set to
    ///     <see langword="false" />.
    /// </remarks>
    public event EventHandler<TreeItemBeingAddedEventArgs>? ItemBeingAdded;

    /// <summary>
    ///     Fires when an item is added to the dynamic tree.
    /// </summary>
    /// <remarks>
    ///     The <see cref="TreeItemAddedEventArgs.RelativeIndex"/> value is a child index in the parent's children
    ///     collection (<see cref="ITreeItem.Children"/>). It is not an index into <see cref="DynamicTreeViewModel.ShownItems"/>.
    /// </remarks>
    public event EventHandler<TreeItemAddedEventArgs>? ItemAdded;

    /// <summary>
    ///     Fires when the user invokes an item: a double-tap on its row, outside its label when the
    ///     label renames on double-tap.
    /// </summary>
    public event EventHandler<DynamicTreeEventArgs>? ItemInvoked;

    /// <summary>
    ///     Fires after somebody expanded or collapsed an item, with <see cref="ExpandItemAsync"/> or
    ///     <see cref="CollapseItemAsync"/>. It does not fire for <see cref="SetExpandedAsync"/>.
    /// </summary>
    public event EventHandler<DynamicTreeEventArgs>? ItemExpansionChanged;

    /// <summary>
    ///     Fires when a shown item asks to be scrolled into view without taking focus.
    /// </summary>
    public event EventHandler<DynamicTreeEventArgs>? BringIntoViewRequested;

    /// <summary>
    ///     Fires before an item is moved within the dynamic tree.
    /// </summary>
    /// <remarks>
    ///     Handlers may veto the move by setting <see cref="TreeItemBeingMovedEventArgs.Proceed" /> to
    ///     <see langword="false" />, or adjust the target parent and index via the event args.
    /// </remarks>
    public event EventHandler<TreeItemBeingMovedEventArgs>? ItemBeingMoved;

    /// <summary>
    ///     Fires after one or more items have been moved within the dynamic tree.
    /// </summary>
    /// <remarks>
    ///     Even single-item moves are reported via <see cref="TreeItemsMovedEventArgs" /> with a single entry
    ///     in <see cref="TreeItemsMovedEventArgs.Moves" />.
    ///     <para>
    ///     Use <see cref="TreeItemsMovedEventArgs.Moves"/> for undo/redo recording. The reported indices are child indices
    ///     (<see cref="ITreeItem.Children"/>) and reflect the actual indices used.
    ///     </para>
    /// </remarks>
    public event EventHandler<TreeItemsMovedEventArgs>? ItemMoved;

    /// <summary>
    ///     Fires whenever the clipboard content or validity changes.
    /// </summary>
    public event EventHandler<ClipboardContentChangedEventArgs>? ClipboardContentChanged;
}
