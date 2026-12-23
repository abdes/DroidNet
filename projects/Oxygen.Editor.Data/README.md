# Oxygen.Editor.Data

[![.NET](https://img.shields.io/badge/.NET-10.0-512BD4)](https://dotnet.microsoft.com/)
[![EF Core](https://img.shields.io/badge/EF%20Core-10.0-512BD4)](https://learn.microsoft.com/ef/core/)
[![SQLite](https://img.shields.io/badge/SQLite-3-003B57)](https://www.sqlite.org/)
[![License](https://img.shields.io/badge/License-MIT-green.svg)](../../LICENSE)

**Persistence layer for the Oxygen Editor**, providing data storage and
retrieval for editor settings, project usage history, and template usage
tracking using Entity Framework Core with SQLite.

## Table of Contents

- [Overview](#overview)
- [Features](#features)
- [Technology Stack](#technology-stack)
- [Architecture](#architecture)
- [Getting Started](#getting-started)
- [Usage Examples](#usage-examples)
- [Data Model](#data-model)
- [API Reference](#api-reference)
- [Database Maintenance](#database-maintenance)
- [Development](#development)
- [Testing](#testing)
- [Contributing](#contributing)
- [License](#license)

## Overview

`Oxygen.Editor.Data` is a self-contained module within the DroidNet monorepo
that provides robust data persistence for the Oxygen game editor. It manages:

- **Project Usage Tracking** — Recently opened projects with session restoration
- **Template Usage Tracking** — Template usage history for the new project
  wizard
- **Module Settings** — Flexible JSON-based configuration storage per editor
  module

The module uses Entity Framework Core with SQLite for local-first,
zero-configuration data storage, optimized for single-user desktop applications
with multi-level caching for performance.

## Features

✅ **Recent Projects Management** — Track and display recently used projects
with usage statistics ✅ **Template History** — Remember frequently used project
templates ✅ **Flexible Settings System** — Store arbitrary module configuration
as JSON with type-safe base classes ✅ **Session Restoration** — Save and
restore last opened scene and content explorer state per project ✅
**Multi-Level Caching** — In-memory caching for high-performance reads ✅
**Change Notifications** — Subscribe to setting changes for reactive UI updates
✅ **EF Core Migrations** — Schema versioning and evolution support ✅
**Design-Time Factory** — Simplified migration workflow with in-memory database
support ✅ **Testable Design** — Uses `Testably.Abstractions.IFileSystem` for
filesystem operations

## Technology Stack

### Core Technologies

- **.NET 10.0** — Target framework (`net10.0-windows10.0.26100.0`)
- **C# 13** — Language features including primary constructors and collection
  expressions
- **Entity Framework Core 10.0** — ORM and database abstraction
- **SQLite** — Embedded relational database

### Key Dependencies

| Package                                | Version | Purpose                              |
| -------------------------------------- | ------- | ------------------------------------ |
| `Microsoft.EntityFrameworkCore`        | 10.0.12 | Database context and change tracking |
| `Microsoft.EntityFrameworkCore.Sqlite` | 10.0.12 | SQLite provider for EF Core          |
| `Microsoft.EntityFrameworkCore.Design` | 10.0.12 | Design-time tools for migrations     |
| `Microsoft.Extensions.Caching.Memory`  | 10.0.12 | In-memory caching layer              |
| `SQLitePCLRaw.lib.e_sqlite3`           | 2.1.12  | Patched native SQLite library        |
| `Testably.Abstractions`                | Latest  | Filesystem abstraction for testing   |
| `System.CommandLine`                   | Latest  | CLI parsing for design-time factory  |

### Project References

- `DroidNet.Config` — Provides `PathFinder` for database location resolution
- `Oxygen.Managed.Core` — Core editor interfaces and types

## Architecture

### High-Level Design

```mermaid
flowchart TB
    %% Application Layer
    subgraph App["Application Layer"]
        direction TB
        A["ViewModels<br/>Controllers<br/>UI Components"]
    end

    %% Service Layer - arranged in columns
    subgraph Services["Service Layer"]
        direction LR
        SM["EditorSettingsManager"]
        PU["ProjectUsageService"]
        TU["TemplateUsageService"]
    end

    %% Caching Layer
    subgraph Cache["Caching Layer"]
        direction TB
        CacheNode["MemoryCache / Dictionary"]
    end

    %% Data Access Layer (EF Core)
    subgraph DAL["Data Access Layer (EF Core)"]
        direction LR
        DB["PersistentState<br/>(DbContext)"]
        S["Settings<br/>(DbSet)"]
        P["ProjectUsageRecords<br/>(DbSet)"]
        T["TemplatesUsageRecords<br/>(DbSet)"]
    end

    SQL["SQLite Database<br/>PersistentState.db"]

    %% Connections
    A --> SM
    A --> PU
    A --> TU

    SM --> CacheNode
    PU --> CacheNode
    TU --> CacheNode

    CacheNode --> DB
    DB --> S
    DB --> P
    DB --> T
    DB --> SQL
```

### Design Patterns

- **Repository Pattern** — Services abstract data access logic
- **Factory Pattern** — `TemplateUsageService` uses context factory for
  concurrency safety
- **Cache-Aside** — Services implement read-through caching with manual
  invalidation
- **Unit of Work** — EF Core DbContext manages transactions and change tracking
- **Data Annotations + Fluent API** — Entity configuration via attributes and
  conventions
- **Strategy Pattern** — Design-time factory supports multiple database
  resolution strategies

### Key Components

#### PersistentState (DbContext)

The central EF Core context managing three DbSets:

- `Settings` — Module configuration storage
- `ProjectUsageRecords` — Project history and state
- `TemplatesUsageRecords` — Template usage tracking

#### Service Layer

**EditorSettingsManager** (`IEditorSettingsManager`)

- Generic key-value storage with JSON serialization
- In-memory caching with `ConcurrentDictionary`
- Change notification support

**ProjectUsageService** (`IProjectUsageService`)

- CRUD operations for project usage records
- `IMemoryCache`-based caching
- Validation and cache coherence management

**TemplateUsageService** (`ITemplateUsageService`)

- Template usage tracking and retrieval
- Factory-based context creation for concurrency safety
- Detached entity cloning to avoid tracking conflicts

#### Models

**Base Classes:**

- `ModuleSettings` — Abstract base with `[Persisted]` attribute support
- `WindowedModuleSettings` — Extends `ModuleSettings` with window position/size

**Entities:**

- `ProjectUsage` — Project metadata and session state
- `TemplateUsage` — Template usage statistics
- `ModuleSetting` — Key-value setting storage

## Getting Started

### Prerequisites

- .NET 10.0 SDK selected by the repository's `global.json`
- (Optional) EF Core CLI tools:
  `dotnet tool install --global dotnet-ef --version 10.0.12`

### Installation

This module is part of the DroidNet monorepo. To use it in your project:

1. **Add project reference:**

   ```xml
   <ItemGroup>
     <ProjectReference Include="$(ProjectsRoot)\Oxygen.Editor.Data\src\Oxygen.Editor.Data.csproj" />
   </ItemGroup>
   ```

2. **Register services in DI container:**

   ```csharp
   // In your host configuration
   services.AddDbContext<PersistentState>(options =>
   {
       var dbPath = pathFinder.GetEditorDataPath() / "PersistentState.db";
       options.UseSqlite($"Data Source={dbPath}");
   });

   services.AddSingleton<IEditorSettingsManager, EditorSettingsManager>();
   services.AddSingleton<IProjectUsageService, ProjectUsageService>();
   services.AddSingleton<ITemplateUsageService>(sp =>
   {
       var cache = sp.GetRequiredService<IMemoryCache>();
       return new TemplateUsageService(() => sp.GetRequiredService<PersistentState>(), cache);
   });
   ```

3. **Apply migrations automatically:**

   ```csharp
   // On application startup
   await using var context = new PersistentState(options);
   await context.Database.MigrateAsync();
   ```

### Quick Example

```csharp
// Track project usage
await projectUsageService.UpdateProjectUsageAsync("MyGame", @"C:\Projects\MyGame");

// Retrieve recent projects
var recentProjects = await projectUsageService.GetMostRecentlyUsedProjectsAsync(10);

// Save a setting
await settingsManager.SaveSettingAsync("Editor", "Theme", "Dark");

// Load a setting with default
var theme = await settingsManager.LoadSettingAsync("Editor", "Theme", "Light");
```

## Usage Examples

### Managing Project Usage

```csharp
// Open a project (tracks usage)
await projectUsageService.UpdateProjectUsageAsync("MyProject", @"C:\Dev\MyProject");

// Get top 5 recent projects
var recent = await projectUsageService.GetMostRecentlyUsedProjectsAsync(5);
foreach (var project in recent)
{
    Console.WriteLine($"{project.Name} - Opened {project.TimesOpened} times");
}

// Update last opened scene (for session restoration)
await projectUsageService.UpdateLastOpenedSceneAsync(
    "MyProject",
    @"C:\Dev\MyProject",
    "Scenes/MainMenu.scene");

// Update content explorer state
await projectUsageService.UpdateContentExplorerStateAsync(
    "MyProject",
    @"C:\Dev\MyProject",
    JsonSerializer.Serialize(new { path = "/Assets", filter = "textures" }));

// Rename or move project
await projectUsageService.UpdateProjectNameAndLocationAsync(
    "OldName",
    @"C:\OldPath",
    "NewName",
    @"C:\NewPath");

// Delete usage record
await projectUsageService.DeleteProjectUsageAsync("MyProject", @"C:\Dev\MyProject");
```

### Managing Template Usage

```csharp
// Record template usage (when creating new project)
await templateUsageService.UpdateTemplateUsageAsync(@"C:\Templates\3DGame.template");

// Get recent templates for wizard
var recentTemplates = await templateUsageService.GetMostRecentlyUsedTemplatesAsync(10);

// Check specific template usage
var usage = await templateUsageService.GetTemplateUsageAsync(@"C:\Templates\3DGame.template");
if (usage != null)
{
    Console.WriteLine($"Used {usage.TimesUsed} times, last on {usage.LastUsedOn}");
}
```

### Managing Settings

**Basic settings operations:**

```csharp
// Save primitive types
await settingsManager.SaveSettingAsync(new Oxygen.Editor.Data.Settings.SettingKey<int>("MyModule", "WindowWidth"), 1920);
await settingsManager.SaveSettingAsync(new Oxygen.Editor.Data.Settings.SettingKey<string>("MyModule", "Theme"), "Dark");
await settingsManager.SaveSettingAsync(new Oxygen.Editor.Data.Settings.SettingKey<bool>("MyModule", "EnableFeature"), true);

// Load with type inference
var width = await settingsManager.LoadSettingAsync<int>(new Oxygen.Editor.Data.Settings.SettingKey<int>("MyModule", "WindowWidth"));
var theme = await settingsManager.LoadSettingAsync<string>(new Oxygen.Editor.Data.Settings.SettingKey<string>("MyModule", "Theme"));

// Load with default value
var height = await settingsManager.LoadSettingAsync(new Oxygen.Editor.Data.Settings.SettingKey<int>("MyModule", "WindowHeight"), 1080);
```

**Custom settings class with [Persisted] attributes (and generated
descriptors):**

```csharp
public sealed partial class EditorSettings : ModuleSettings
{
    // IMPORTANT: To use the settings source generator, make the class `partial` and define a
    // private new const string ModuleName that will be used to generate typed SettingKeys.
    private new const string ModuleName = "Oxygen.Editor.Data.Editor";

    public EditorSettings() : base(ModuleName) { }

    [Persisted]
    public string Theme { get; set; } = "Light";

    [Persisted]
    public int AutoSaveInterval { get; set; } = 300; // seconds

    [Persisted]
    public bool ShowLineNumbers { get; set; } = true;

    // Not persisted (no attribute)
    public bool IsDirtyFlag { get; set; }
}

// Usage
var settings = new EditorSettings();
await settings.LoadAsync(settingsManager);

settings.Theme = "Dark";
settings.AutoSaveInterval = 600;

if (settings.IsDirty)
{
    await settings.SaveAsync(settingsManager);
}
```

**Windowed module settings:**

```csharp
public sealed partial class DockingModuleSettings : WindowedModuleSettings
{
    private new const string ModuleName = "Oxygen.Editor.Data.Docking";

    public DockingModuleSettings() : base(ModuleName) { }

    [Persisted]
    public string LayoutFile { get; set; } = "default.layout";
    // WindowPosition and WindowSize are automatically persisted/described
}

// Usage
var settings = new DockingModuleSettings();
await settings.LoadAsync(settingsManager);

// WindowPosition and WindowSize are automatically persisted
settings.WindowPosition = new Point(100, 100);
settings.WindowSize = new Size(1920, 1080);
settings.LayoutFile = "custom.layout";

await settings.SaveAsync(settingsManager);
```

**Change notifications:**

```csharp
// Subscribe to setting changes using typed SettingKey and IObservable
using var subscription = settingsManager
    .WhenSettingChanged(new Oxygen.Editor.Data.Settings.SettingKey<string>("Editor", "Theme"))
    .Subscribe(evt =>
    {
        var newTheme = evt.NewValue; // typed value already deserialized
        Console.WriteLine($"Theme changed to: {newTheme}");
        // Update UI
    });
```

---

### Settings Source Generator

This project provides a compile-time source generator that automatically builds
typed `SettingDescriptor<T>` instances and registers them with the static
provider.

Highlights:

- The generator scans `partial` classes that inherit from `ModuleSettings` and
  require a `private new const string ModuleName` to build keys.
- For each property annotated with `[Persisted]`, the generator emits a typed
  `SettingDescriptor<T>` and registers it via a file-scoped module initializer.
- `Display`, `Category`, and validation attributes are preserved in the
  generated descriptors.
- Diagnostic codes: errors like `SETGEN001`/`SETGEN002`/`SETGEN103` and warnings
  like `SETGEN101`/`SETGEN102`/`SETGEN201` help guide correct usage.

See [the source generator](docs/settings-source-generator.md) for the full
design and `projects/Oxygen.Editor.Data/Generators/README.md` for a compact
developer summary.

## Data Model

The persistence layer uses three primary tables. For detailed documentation, see
[Data Model Documentation](docs/data-model.md).

### Quick Reference

| Entity          | Purpose                 | Key Fields                                                         |
| --------------- | ----------------------- | ------------------------------------------------------------------ |
| `ProjectUsage`  | Project history & state | `Name`, `Location`, `LastUsedOn`, `TimesOpened`, `LastOpenedScene` |
| `TemplateUsage` | Template usage tracking | `Location`, `LastUsedOn`, `TimesUsed`                              |
| `ModuleSetting` | Module configuration    | `SettingsModule`, `Name`, `JsonValue`                              |

**Entity Relationship:**

```mermaid
erDiagram
    ProjectsUsage {
        int Id PK
        string Name
        string Location
        int TimesOpened
        datetime LastUsedOn
    }
    TemplatesUsageRecords {
        int Id PK
        string Location UK
        int TimesUsed
    }
    Settings {
        int Id PK
        string Module
        string Name
        int Scope
        string ScopeId
        string JsonValue
    }
```

## API Reference

### IEditorSettingsManager

```csharp
Task SaveSettingAsync<T>(SettingKey<T> key, T value, SettingContext? settingContext = null, CancellationToken ct = default);
Task<T?> LoadSettingAsync<T>(SettingKey<T> key, SettingContext? settingContext = null, CancellationToken ct = default);
Task<T> LoadSettingAsync<T>(SettingKey<T> key, T defaultValue, SettingContext? settingContext = null, CancellationToken ct = default);
IObservable<SettingChangedEvent<T>> WhenSettingChanged<T>(SettingKey<T> key);
void ClearCache();
```

### IProjectUsageService

```csharp
Task<bool> HasRecentlyUsedProjectsAsync();
Task<IList<ProjectUsage>> GetMostRecentlyUsedProjectsAsync(uint sizeLimit = 10);
Task<ProjectUsage?> GetProjectUsageAsync(string name, string location);
Task UpdateProjectUsageAsync(string name, string location);
Task UpdateContentExplorerStateAsync(string name, string location, string contentExplorerState);
Task UpdateLastOpenedSceneAsync(string name, string location, string lastOpenedScene);
Task UpdateProjectNameAndLocationAsync(string oldName, string oldLocation, string newName, string? newLocation = null);
Task DeleteProjectUsageAsync(string name, string location);
```

### ITemplateUsageService

```csharp
Task<bool> HasRecentlyUsedTemplatesAsync();
Task<IList<TemplateUsage>> GetMostRecentlyUsedTemplatesAsync(int sizeLimit = 10);
Task<TemplateUsage?> GetTemplateUsageAsync(string location);
Task UpdateTemplateUsageAsync(string location);
Task DeleteTemplateUsageAsync(string location);
```

## Database Maintenance

### EF Core Migrations

The project uses Entity Framework Core migrations for schema versioning. For
comprehensive migration workflows, see
[Database Maintenance Guide](docs/database-maintenance.md).

#### Quick Commands

**Create a migration:**

```powershell
dotnet ef migrations add <Name> `
  --project projects/Oxygen.Editor.Data/src `
  --startup-project projects/Oxygen.Editor.Data/src `
  --framework net10.0-windows10.0.26100.0 `
  -- --use-in-memory-db
```

**Apply migrations:**

```powershell
dotnet ef database update `
  --project projects/Oxygen.Editor.Data/src `
  --startup-project projects/Oxygen.Editor.Data/src `
  --framework net10.0-windows10.0.26100.0 `
  -- --mode=dev
```

**List migrations:**

```powershell
dotnet ef migrations list `
  --project projects/Oxygen.Editor.Data/src `
  --startup-project projects/Oxygen.Editor.Data/src
```

### Design-Time Factory

The `DesignTimePersistentStateFactory` supports three database resolution modes:

| Argument             | Description                                                     |
| -------------------- | --------------------------------------------------------------- |
| `--mode <dev\|real>` | Uses `PathFinder` to resolve database location (default: `dev`) |
| `--use-in-memory-db` | Creates in-memory SQLite database (recommended for migrations)  |
| `--db-path <path>`   | Explicit path to database file                                  |

Use `--use-in-memory-db` for safe migration generation, then apply to file-based
DB for testing.

## Development

### Project Structure

```text
src/
├── Models/                  # Entity definitions
│   ├── ModuleSetting.cs
│   ├── ModuleSettings.cs
│   ├── ProjectUsage.cs
│   ├── TemplateUsage.cs
│   ├── WindowedModuleSettings.cs
│   └── PersistedAttribute.cs
├── Migrations/              # EF Core migrations
│   ├── 20241124075532_InitialCreate.cs
│   └── 20241126135247_AddModuleSetting.cs
├── PersistentState.cs       # DbContext
├── DesignTimePersistentStateFactory.cs
├── EditorSettingsManager.cs
├── ProjectUsageService.cs
├── TemplateUsageService.cs
└── *.csproj

docs/
├── batching.md              # Saving several settings at once
├── data-model.md            # Detailed data model documentation
├── database-maintenance.md        # EF Core tooling guide
├── settings-management.md   # Design of the settings
└── settings-source-generator.md      # Descriptors of settings, generated

tests/                       # (Future: unit and integration tests)
```

### Building

```powershell
# Build the project
./tooling/Build.ps1 -Solution projects/Oxygen.Editor.Data/src/Oxygen.Editor.Data.csproj

# Build with detailed logging
./tooling/Build.ps1 -Solution projects/Oxygen.Editor.Data/src/Oxygen.Editor.Data.csproj -Verbosity detailed
```

### Code Style

This project follows the DroidNet C# coding standards:

- C# 13 language features enabled
- Nullable reference types enabled
- Implicit usings enabled
- Explicit access modifiers required
- `this.` qualifier for instance members
- StyleCop, Roslynator, and Meziantou analyzers enforced

See [C# style](../../AGENTS.md#design-and-code) for complete guidelines.

## Testing

### Test Strategy

_Note: Test projects are planned but not yet implemented._

**Planned coverage:**

- **Unit Tests** — Service layer logic with mocked DbContext
- **Integration Tests** — Full service layer with in-memory SQLite database
- **Migration Tests** — Verify Up/Down migrations apply cleanly

### Generator Tests

- Descriptor generation for persisted properties
- Diagnostics produced for invalid classes or properties
- Integration scenarios to ensure descriptors are registered and validator
  attributes run at runtime Be sure to run these tests during changes to the
  generator itself.

**Test framework:** MSTest with AwesomeAssertions

**Mocking:** Moq for service dependencies, `Testably.Abstractions.Testing` for
filesystem

### Running Tests (Future)

```powershell
# Run all tests
traverse Invoke-Tests --start projects/Oxygen.Editor.Data/tests

# Run generator tests only
traverse Invoke-Tests --start projects/Oxygen.Editor.Data/Generators/tests
```

For coverage, see [coverage](../../tooling/doc/build.md#coverage).

## Contributing

Contributions are welcome! This project follows DroidNet repository conventions.

### Development Workflow

1. **Create a feature branch:**

   ```powershell
   git checkout -b feature/my-feature
   ```

2. **Make changes following coding standards**

   - If you modify the source generator or attribute code, run generator unit
     tests:

     ```powershell
     traverse Invoke-Tests --start projects/Oxygen.Editor.Data/Generators/tests
     ```

3. **Add tests** (when test infrastructure exists)

4. **Create migration if schema changes:**

   ```powershell
   dotnet ef migrations add MyFeature -- --use-in-memory-db
   ```

5. **Build and verify:**

   ```powershell
   ./tooling/Build.ps1 -Solution projects/Oxygen.Editor.Data/src/Oxygen.Editor.Data.csproj
   ```

6. **Commit and push:**

   ```powershell
   git add .
   git commit -m "feat: add my feature"
   git push origin feature/my-feature
   ```

7. **Create pull request**

### Coding Standards

- Follow [C# style](../../AGENTS.md#design-and-code)
- Use descriptive migration names (e.g., `AddTemplateUsageTable`)
- Document public APIs with XML comments
- Keep service methods focused and testable
- Use async/await consistently
- Validate inputs at service boundaries

### Pull Request Guidelines

- Ensure all builds pass
- Update documentation if API changes
- Include migration files with schema changes
- Add tests for new functionality (when infrastructure exists)
- Keep PRs focused on a single concern

## License

This project is licensed under the MIT License. See [LICENSE](../../LICENSE) for
details.

---

## Additional Resources

- [Settings management](docs/settings-management.md) and
  [saving several settings at once](docs/batching.md)
- [Data Model Documentation](docs/data-model.md) — Detailed entity schemas and
  relationships
- [Database Maintenance Guide](docs/database-maintenance.md) — EF Core tooling
  and migration workflows
- [DroidNet Repository](https://github.com/abdes/DroidNet) — Parent monorepo
- [Entity Framework Core Docs](https://learn.microsoft.com/ef/core/) — Official
  EF Core documentation
- [SQLite Documentation](https://www.sqlite.org/docs.html) — SQLite reference
