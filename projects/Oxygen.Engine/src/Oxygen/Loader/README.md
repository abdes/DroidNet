# Graphics Backend Loader

The Graphics Backend Loader is a singleton responsible for dynamically loading
and instantiating a concrete graphics backend implementation (e.g. Direct3D12,
Headless). It supports two mutually exclusive initialization modes—`strict` and
`relaxed`—to accommodate both engine runtime and editor / tooling use cases.

---

## Initialization Modes

### Strict Mode (`GetInstance`)

Use when the first access is guaranteed to originate from the main executable
module. Enforcement:

- First call must come from the main executable module (checked via return
  address → module handle).
- Subsequent optional resets (injecting custom `PlatformServices`) must also
  originate from the main module.
- Loader methods (`LoadBackend`, `UnloadBackend`, `ListAdapters`) enforce the
  main-module restriction.

### Relaxed Mode (`GetInstanceRelaxed`)

Use when initialization may legitimately occur from a non-executable module
(e.g. an editor interop DLL). Behavior:

- First call may come from any module; its module handle becomes the "origin
  module".
- All subsequent calls (including resets) must come from the same module; any
  mismatch throws `loader::InvalidOperationError`.
- Main-module enforcement is skipped in this mode.
- Backend DLL search base prefers the origin module's directory, falling back to
  the executable directory if the origin cannot be resolved.

### Mutual Exclusivity

Whichever mode is used first locks the loader. Calling the other accessor after
initialization throws `loader::InvalidOperationError`.

### Choosing a Mode

| Scenario                                     | Recommended Mode                |
| -------------------------------------------- | ------------------------------- |
| Game / shipped runtime                       | Strict                          |
| Unit tests needing controlled injection      | Strict (with platform override) |
| Editor hosting through a plugin / bridge DLL | Relaxed                         |
| Dynamic tool loaded into process post-start  | Relaxed                         |

---

## Backend Module Resolution

When loading a backend, the loader constructs a backend DLL name (e.g.
`Oxygen.Graphics.Direct3D12.dll`, debug builds receive a `-d` suffix). The full
path is resolved as follows:

1. If in relaxed mode and an origin module directory was captured: use that
   directory as base.
2. Otherwise use the executable directory returned by `PlatformServices`.

If the DLL cannot be located or loaded, a `std::runtime_error` is thrown.

## Listing Adapters

`ListAdapters(backend)` loads the backend module, calls its `EnumerateAdapters`
entry point and releases the module, without creating a backend instance. Each
`loader::GraphicsAdapter` carries the name, vendor and PCI device ids, dedicated
memory, display connection, typed device features (none when no device could be
created), the requirements it misses and whether the backend selects it without
hints. The D3D12 backend probes each adapter with a short-lived device to report
capabilities; listing is an explicit diagnostic action, whereas startup creates
a device only on the selected adapter. The host's `--list-gpus` option prints
this list.

---

## Unloading a Backend

A backend module really leaves the process, and can be loaded again. The loader
releases it when the last owner of the backend has gone after `UnloadBackend`,
and at the end of each `ListAdapters`.

So a backend must not provide a
[truly global object](../../../design/truly-global-objects/README.md#the-provider-stays):
the module that provides one is never unloaded, and loading it again would give
the old code without an error. A backend uses such objects from the DLLs of the
engine that stay, and has no copy of their code. The Direct3D 12 and Headless
backends do this.

---

## Configuration Data

When an application initializes the Oxygen graphics system, it first constructs
a configuration data structure (`config data`) that describes its graphics
requirements—such as debug options, device preferences, and backend-specific
settings. This `config data` is then handed off to the loader, which is
responsible for dynamically selecting and loading the appropriate graphics
backend (such as Direct3D12 or Vulkan). Before passing the configuration to the
backend, the loader serializes the `config data` into a JSON string, producing a
`serialized config data` object. This serialized form is then passed across the
module boundary to the backend.

Serializing the configuration to JSON provides several key benefits. Most
importantly, it avoids the issues associated with passing STL types (like
`std::string` or `std::optional`) across DLL boundaries, which can lead to ABI
incompatibilities and runtime errors due to differences in compiler settings or
standard library implementations. By using a plain JSON string (with a pointer
and size), the loader ensures safe and reliable communication between the
application, loader, and backend, regardless of their individual build
environments.

Additionally, JSON is a widely supported, human-readable format, making it easy
to inspect, debug, and extend configuration data. This approach decouples the
application and backend implementations, enabling flexible, robust, and
forward-compatible graphics system initialization.

Below is an example of how the config data is setup on the application side:

```cpp
#include <Oxygen/Config/GraphicsConfig.h>
#include <Oxygen/Loader/GraphicsBackendLoader.h>

oxygen::GraphicsConfig config{};
config.enable_debug_layer = true;
config.enable_validation = true;
config.enable_aftermath = false;     // Default: disabled in all builds
config.enable_imgui = true;          // Example additional flag
config.enable_vsync = true;          // VSync preference
config.preferred_card_name = "NVIDIA"; // Or preferred_card_device_id
config.require_display = false;
config.headless = false;
config.frame_capture = {
  .provider = oxygen::FrameCaptureProvider::kRenderDoc,
  .init_mode = oxygen::FrameCaptureInitMode::kAttachedOnly,
  .startup_trigger = oxygen::FrameCaptureStartupTrigger::kNextFrame,
  .capture_file_template = "captures/render_scene",
};
config.extra = R"({"custom_option": 42, "shader_cache": true})"; // Backend-specific JSON

// Graphics tooling policy:
// - Debug builds default to enable_debug_layer=true and enable_aftermath=false
// - Release builds default to both being false
// - enable_debug_layer and enable_aftermath are mutually exclusive

// Strict mode (engine runtime)
auto& loader_strict = oxygen::GraphicsBackendLoader::GetInstance();
oxygen::PathFinderConfig path_finder_config {};
auto graphics_strict = loader_strict.LoadBackend(
  oxygen::graphics::BackendType::kDirect3D12, config, path_finder_config);

// Relaxed mode (e.g., editor plugin) – call only if strict not already used
// auto& loader_relaxed = oxygen::GraphicsBackendLoader::GetInstanceRelaxed();
// auto graphics_relaxed = loader_relaxed.LoadBackend(
//   oxygen::graphics::BackendType::kDirect3D12, config, path_finder_config);
```

When this data is passed to the Loader, it gets serialized into a JSON format,
producing an equivalent string as following:

```json
{
  "backend_type": "Direct3D12",
  "enable_debug_layer": true,
  "enable_validation": true,
  "enable_aftermath": false,
  "headless": false,
  "enable_imgui": true,
  "enable_vsync": true,
  "frame_capture": {
    "provider": "renderdoc",
    "init_mode": "attached",
    "startup_trigger": "next",
    "module_path": "",
    "capture_file_template": "captures/render_scene"
  },
  "preferred_card_name": "NVIDIA",
  "require_display": false,
  "custom_option": 42,
  "shader_cache": true
}
```

That serialized config data is then passed to the dynamically loaded backend
using the `CreateBackend` entry point in the loaded module. Implementation of
that entry point should parse the serialized string and use it as appropriate to
setup the graphics backend:

```cpp
void* CreateBackend(const SerializedBackendConfig& config,
                    const SerializedPathFinderConfig& path_finder_config)
{
  std::string json(config.json_data, config.size);
  auto parsed = nlohmann::json::parse(json);
  std::string paths_json(path_finder_config.json_data, path_finder_config.size);
  auto parsed_paths = nlohmann::json::parse(paths_json);
  // Example: read settings
  const bool enable_debug_layer = parsed.value("enable_debug_layer", false);
  const std::string backend = parsed.value("backend_type", "");
  const auto frame_capture = parsed.value("frame_capture", nlohmann::json::object());
  const std::string frame_capture_provider
    = frame_capture.value("provider", "none");
  const std::string workspace_root
    = parsed_paths.value("workspace_root_path", "");
  // ... construct and return backend implementation instance ...
}
```

---

## Error Handling Summary

| Condition                                     | Exception / Result              |
| --------------------------------------------- | ------------------------------- |
| Strict mode first call not from main module   | `loader::InvalidOperationError` |
| Calling other mode after initialization       | `loader::InvalidOperationError` |
| Relaxed subsequent call from different module | `loader::InvalidOperationError` |
| Backend DLL load failure                      | `std::runtime_error`            |
| Symbol resolution failure                     | `std::runtime_error`            |

---

## Testing & Resets

The first-access tests run strict and relaxed initialization with default and
injected services in separate processes, without loading a graphics backend.
Both accessors use explicit branches for static service initialization: MSVC
14.51.36231 miscompiles the equivalent conditional expression into a self-move,
leaving the shared pointer empty. Preserve the explicit branches when changing
these initializers.

Both modes allow injecting a custom `PlatformServices` instance on subsequent
calls for test isolation, subject to their mode-specific module origin rules.
Resetting recreates the internal implementation and discards any previously
loaded backend instance.

---

## Future Improvements (Potential)

- Cross-platform implementations of `GetModuleDirectory`.
- Optional query API to introspect current loader mode.
- More granular diagnostics / tracing hooks.
