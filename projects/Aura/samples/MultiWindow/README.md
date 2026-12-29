# Aura Multi-Window Sample

This sample demonstrates Aura's comprehensive multi-window management
capabilities for WinUI 3 applications, including the new WindowBackdropService
for visual effects.

## Features Demonstrated

### 🪟 Multi-Window Management

- **Window Factory Pattern** - Create windows using dependency injection
- **Window Lifecycle Tracking** - Monitor creation, activation, and closure
  events
- **Window Context Management** - Track metadata, state, and window
  relationships

### 🎨 Theme Synchronization

- **Centralized Theme Coordination** - WindowManagerService manages all theme
  changes
- **Automatic Theme Application** - New windows receive current theme on
  creation
- **Cross-Window Theme Updates** - Theme changes propagate instantly to all open
  windows
- **Zero-Configuration Windows** - Individual windows don't need theme-handling
  code
- **Thread-Safe Updates** - Theme changes marshaled to UI thread automatically

### 🌈 Window Backdrop Effects (NEW)

- **WindowBackdropService** - Automatic backdrop application via event
  subscription
- **Multiple Backdrop Types** - None, Mica, MicaAlt, and Acrylic materials
- **Live Changes** - Choose a backdrop on the page or in Window > Backdrop
  Style: every open window has it at once, and every new one. "That of its
  category" gives each window its own again: Mica, or a solid color for tools
- **Visual Material System** - Leverage WinUI 3's SystemBackdrop APIs

### 📑 Different Window Types

- **Main Windows** - Full-featured application windows
- **Tool Windows** - Small windows that belong to the window they are opened
  from
- **Document Windows** - Routed windows that show document tabs

### Tool Windows

**New Tool Window** (Ctrl+Shift+T) opens an Aura `ToolWindow` that belongs to
the main window. `DemoToolWindows` opens them. To try:

- **Move it** outside the main window, or to another display. It stays above the
  main window, and other programs can cover it.
- **Use both at once** - Its slider changes how opaque the main window is.
- **Minimize the main window** - The tool goes with it, and comes back with it.
  It has no button in the taskbar.
- **Refuse to close** - While it is checked, neither the tool nor the main
  window closes.
- **New tool of this tool** opens one that belongs to the tool. Closing the
  first closes both.
- **Close a tool and open another** - It opens where the last one was closed, in
  the same size.

### Documents Across Windows

The sample's documents (`DemoDocumentTabSource`) have one tab each, in one
window. Every window that shows documents is a routed window whose shell binds
the sample's tab source (`IManagedWindow.DocumentTabSource`).

- **New Document** opens a tab in the main window; **New Document Window** opens
  a document window with a new document. **Edit / Save** in a document window
  marks its document unsaved and back, and its tab follows.
- **Move** - Drag a tab onto another window's tab strip to move its document
  there, or outside every window: `DemoDocumentWindows`, the sample's
  `IDocumentWindowFactory`, opens a document window where the tab was dropped.
  Esc cancels the drag, and the tab goes back.
- **Pin lock** - "New Pinned Document" opens a tab in the main window whose
  metadata sets `IsPinnedHint` and `IsPinLockedHint`: it has no pin button, the
  user cannot unpin it, and it cannot be dragged out.
- **Close** - Closing a tab raises `DocumentClosing`, whose veto the sample
  turns into a confirmation in that window (unless the close is forced, or "Ask
  before closing documents" is off). Closing a window closes its documents
  first, asking about each one there; Cancel keeps the window open. A document
  window closes by itself once its last tab was closed or moved away.

### ⚡ Reactive Events

- **Observable Event Streams** - Subscribe to window lifecycle events using Rx
- **Real-time UI Updates** - Window list updates automatically on state changes
- **Event-Driven Architecture** - Clean separation of concerns

## Running the Sample

### Prerequisites

- The .NET SDK that `global.json` selects
- Windows 10 version 1809 (build 17763) or later
- Visual Studio 2026 recommended

### Build and Run

```powershell
./tooling/Build.ps1 -Solution projects/Aura/samples/MultiWindow/Aura.MultiWindow.App.csproj
dotnet run --no-build --project projects/Aura/samples/MultiWindow/Aura.MultiWindow.App.csproj
```

Or set `Aura.MultiWindow.App` as the startup project in Visual Studio and press
F5.

## Architecture

### Key Components

#### WindowManagerService

The core service managing window lifecycle:

- Creates windows using `IWindowFactory`
- Tracks all open windows in a thread-safe collection
- Publishes lifecycle events (Created, Activated, Closed)
- Applies themes to new windows automatically

#### WindowContext

Encapsulates window metadata:

- Unique identifier (GUID)
- Window title and type
- Creation and activation timestamps
- Custom metadata dictionary
- Activation state

#### IWindowFactory

Factory interface for creating windows:

- Resolves windows from DI container
- Supports generic and type-name-based creation
- Enables proper service injection into windows

### Service Registration

```csharp
var serviceCollection = new ServiceCollection();

// Add window management services with backdrop service and decoration settings
serviceCollection.WithAura(options => options
    .WithBackdropService()
    .WithDecorationSettings());

// Register menu providers using standard DI patterns
serviceCollection.RegisterMenus();

// Register window types
serviceCollection.AddWindow<MainWindow>();
serviceCollection.AddWindow<RoutedWindow>();
```

### Menu System

The sample demonstrates how to create and register menu providers for use in
window decorations:

#### Menu Configuration

Menus are configured in a dedicated `MenuConfiguration.cs` file that provides:

- **Main Menu** - Full application menu with File, Window, View, and Help
  sections
- **Window Menu** - Simplified menu for tool windows with Close and Options

```csharp
public static class MenuConfiguration
{
    public const string MainMenuId = "App.MainMenu";
    public const string WindowMenuId = "App.WindowMenu";

    public static IServiceCollection RegisterMenus(this IServiceCollection services)
    {
        // Register main application menu
        services.AddSingleton<IMenuProvider>(
            new MenuProvider(MainMenuId, BuildMainMenu));

        // Register window management menu for tool windows
        services.AddSingleton<IMenuProvider>(
            new MenuProvider(WindowMenuId, BuildWindowMenu));

        return services;
    }

    private static MenuBuilder BuildMainMenu()
    {
        var builder = new MenuBuilder();

        // File Menu with icons (FontIconSource, size 16) and accelerators
        builder.AddSubmenu("File", fileMenu =>
        {
            fileMenu.AddMenuItem("New Document Window",
                icon: new FontIconSource { Glyph = "\uE8A5", FontSize = 16 },
                acceleratorText: "Ctrl+N");
            fileMenu.AddMenuItem("New Tool Window",
                icon: new FontIconSource { Glyph = "\uE8A7", FontSize = 16 });
            fileMenu.AddSeparator();
            fileMenu.AddMenuItem("Exit",
                icon: new FontIconSource { Glyph = "\uE8BB", FontSize = 16 },
                acceleratorText: "Alt+F4");
        }, new FontIconSource { Glyph = "\uE8B7", FontSize = 16 });

        // Window Menu with backdrop selection
        builder.AddSubmenu("Window", windowMenu =>
        {
            windowMenu.AddMenuItem("Close All Windows",
                icon: new SymbolIconSource { Symbol = Symbol.ClosePane });
            windowMenu.AddSeparator();
            windowMenu.AddSubmenu("Backdrop Style", backdropMenu =>
            {
                backdropMenu.AddMenuItem("None");
                backdropMenu.AddMenuItem("Mica");
                backdropMenu.AddMenuItem("Mica Alt");
                backdropMenu.AddMenuItem("Acrylic");
            });
        });

        // View and Help menus...
        return builder;
    }
}
```

#### Using Menus with Window Decorations

When creating windows, specify the menu provider ID in the decoration:

```csharp
// Document window with full main menu
var decoration = WindowDecorationBuilder.ForDocumentWindow()
    .WithBackdrop(BackdropKind.Mica)
    .WithMenu(MenuConfiguration.MainMenuId, isCompact: false)
    .Build();

var context = await windowManager.CreateWindowAsync<RoutedWindow>(
    category: WindowCategory.Document,
    title: "My Document",
    decoration: decoration);

// Tool window that belongs to another window
var tool = await windowFactory.CreateOwnedWindow<ToolWindow>(WindowCategory.Tool, ownerId);
tool.Title = "My Tool";
tool.View = new MyToolView();
tool.Activate();
```

#### Menu Structure

**Main Menu Features:**

- File menu with New Document/Tool Window commands and Exit
- Window menu with Close All, Backdrop Style selection, and layout options
  (Cascade, Tile)
- View menu with toolbar/status bar toggles, Refresh, and Full Screen
- Help menu with Documentation and About

**Window Menu Features:**

- Close command with Alt+F4 accelerator
- Options submenu with Always on Top and Transparent toggles

All menu items include appropriate icons and keyboard accelerators for enhanced
usability.

### Backdrop Service Usage

The WindowBackdropService automatically observes window lifecycle events and
applies backdrops based on window decoration settings:

```csharp
// Create a decoration with a specific backdrop
var decoration = new WindowDecorationOptions
{
    Category = WindowCategory.Tool,
    Backdrop = BackdropKind.Mica,
};

// Apply backdrop to window context
var backdropService = serviceProvider.GetRequiredService<WindowBackdropService>();
var decoratedContext = context with { Decoration = decoration };
backdropService.ApplyBackdrop(decoratedContext);
```

### Creating Windows

```csharp
// Create a window with the decoration of its category
var window = await windowFactory.CreateDecoratedWindow<RoutedWindow>(WindowCategory.Secondary);

// Give it a value that others can read, or follow with MetadataChanged
windowManager.SetMetadata(window.AppWindow.Id, "Feature", "Calculator");
window.Activate();
```

### Subscribing to Events

```csharp
// Subscribe to all window events
windowManager.WindowEvents.Subscribe(evt =>
{
    switch (evt.EventType)
    {
        case WindowLifecycleEventType.Created:
            Console.WriteLine($"Window created: {evt.Context.Title}");
            break;
        case WindowLifecycleEventType.Activated:
            Console.WriteLine($"Window activated: {evt.Context.Title}");
            break;
        case WindowLifecycleEventType.Closed:
            Console.WriteLine($"Window closed: {evt.Context.Title}");
            break;
    }
});

// Filter for specific event types
windowManager.WindowEvents
    .Where(evt => evt.EventType == WindowLifecycleEventType.Created)
    .Subscribe(evt => HandleNewWindow(evt.Context));
```

## Keyboard Shortcuts

- **Ctrl+Shift+N** - Create new main window
- **Ctrl+Shift+T** - Create new tool window
- **Ctrl+Shift+D** - Create new document window
- **Ctrl+Shift+W** - Close all windows

## Code Highlights

### C# 13 Features Used

- **Primary Constructors** - Simplified constructor syntax
- **Collection Expressions** - Modern collection initialization `[]`
- **Field keyword** - Used in property accessors
- **Required members** - Ensure proper initialization

### Modern Patterns

- **Record types** - Immutable data models with value semantics
- **Pattern matching** - Enhanced switch expressions
- **Async/await** - Asynchronous window operations
- **Reactive Extensions** - Event streaming with System.Reactive
- **Source Generators** - CommunityToolkit.Mvvm for MVVM boilerplate

## Integration with Aura

This sample integrates with several Aura components:

### Centralized Theme Management

**Important Architecture Note:** Theme synchronization is handled entirely by
the `WindowManagerService`. Individual windows do NOT need to subscribe to theme
changes or handle theme application themselves.

- **WindowManagerService** - Automatically applies themes to all windows:
  - Subscribes to `AppearanceSettings.PropertyChanged`
  - Applies theme to new windows on creation
  - Propagates theme changes to all open windows instantly
  - Thread-safe with automatic UI thread marshaling

- **AppThemeModeService** - Low-level theme application API (called by
  WindowManagerService)

- **AppearanceSettingsService** - Persists theme preferences and fires
  PropertyChanged events

**Best Practice:** Window implementations should remain simple and focused on
their specific UI. Don't add theme subscription code to individual windows - let
WindowManagerService handle it centrally. This ensures:

- Single source of truth for theme coordination
- No duplicate subscriptions or race conditions
- Easier testing and maintenance
- Better performance (one subscription vs. N subscriptions)

### Other Aura Components

- **MainShellViewModel** - Can be used in any window
- **MainShellView** - Provides custom title bar and branding

## Extending the Sample

### Adding Custom Window Types

1. Create a new window class:

   ```csharp
   public sealed partial class CustomWindow : Window
   {
       public CustomWindow(IMyService service)
       {
           this.InitializeComponent();
           // Use injected services
       }
   }
   ```

2. Register the window:

   ```csharp
   serviceCollection.AddWindow<CustomWindow>();
   ```

3. Create instances:

   ```csharp
   await windowManager.CreateWindowAsync<CustomWindow>(
       windowType: "Custom",
       title: "My Custom Window");
   ```

### Custom Window Factory

Implement `IWindowFactory` for advanced scenarios:

```csharp
public class CustomWindowFactory : IWindowFactory
{
    public TWindow CreateWindow<TWindow>() where TWindow : Window
    {
        // Custom creation logic
        // E.g., window pooling, specialized initialization
    }
}

// Register custom factory
serviceCollection.WithAura(options => options
    .WithCustomWindowFactory<CustomWindowFactory>());
```

## Related Documentation

- [Aura README](../../README.md) - Main Aura documentation
- [DroidNet.Routing](../../../Routing/Routing.WinUI/README.md) - Navigation
  framework
- [DroidNet.Hosting](../../../Hosting/README.md) - Application hosting

## License

This sample is part of the DroidNet.Aura project and is licensed under the MIT
License.
