# DroidNet Controls Helpers

The `Controls.Helpers` library provides essential helper classes and utilities
to support various UI controls and components in .NET desktop applications,
particularly those built using WinUI 3.

## Key Features

- **Selection Models**: A set of abstract base classes
  (`SingleSelectionModel<T>` and `MultipleSelectionModel<T>`) for managing
  selection states in UI controls like lists, trees, and grids. These models
  enforce specific selection rules (single/multiple) and provide a consistent
  API for working with selected items.
- **SelectionObservableCollection<T>**: A custom observable collection that
  manages the `IsSelected` property of its items when they are added or removed,
  ensuring that selected items remain in sync with the underlying data model.

- **ElementPresence**: `WhileLoaded(enter, leave)` tells an element when it
  comes into a window and when it is gone from it, always in pairs. WinUI raises
  `Unloaded` late, so an element that moves to another window can be loaded
  there before it is told that it left. Use it instead of `Loaded` and
  `Unloaded` in every view and control that starts something in one and ends it
  in the other:

  ```csharp
  this.WhileLoaded(this.ObserveModel, this.StopObservingModel);
  ```

## Usage

1. First, install the `DroidNet.Controls.Helpers` package via NuGet:

   ```shell
   dotnet add DroidNet.Controls.Helpers
   ```

2. Import the required namespaces in your code or XAML file:

   ```csharp
   using DroidNet.Controls;
   ```

## Samples & Examples

Explore the following sample projects for working examples demonstrating various
features and use cases of the `Controls.Helpers` library:

- [DynamicTree Control](../DynamicTree/README.md): Demonstrates using the
  `SelectionObservableCollection<T>` and custom selection models to manage
  selected items in a dynamic tree view control.

_Happy coding! 🚀_
