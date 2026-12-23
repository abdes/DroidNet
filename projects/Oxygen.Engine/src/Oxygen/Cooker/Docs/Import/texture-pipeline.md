# Texture pipeline

**Status:** Aligned Design (Phase 5) **Date:** 2026-01-15 **Last updated:**
2026-12-10 **Parent:**
[importing content](../../../../../design/content/importing/README.md)

---

## Overview

This document specifies the **TexturePipeline** used by async imports to
parallelize texture cooking within **a single import job**. The pipeline is
compute-only and must preserve **byte-for-byte parity** with the legacy
synchronous texture importer, including placeholder behavior and cooked payload
format.

Core properties:

- **Decode → process → mips → format conversion/compression → packing**
- **No indices**: returns `CookedTexturePayload` for the job to emit
- **Job-scoped**: created per job and started in the job’s child nursery
- **ThreadPool offload**: heavy stages run on `co::ThreadPool`
- **Optional async file reads**: when configured with an `IAsyncFileReader`, the
  pipeline may resolve `WorkItem::source_path` into bytes (read-only).
- **Reuse existing cookers**: `TextureCooker` and `TextureEmissionUtils` define
  the canonical behavior
- **Planner‑gated**: the planner submits work only when dependencies are ready
  (textures typically have no upstream dependencies)
- **Always hashed**: the pipeline always computes the payload `content_hash`,
  the full SHA-256 of the payload bytes it holds.

The concrete stage graph and data contracts are specified in **Pipeline Stages
(Legacy Cooker Parity)** and **Cooked Output Contract**.

---

## Alignment With Current Architecture

The concurrency and lifetime model of all pipelines is defined in
[import jobs](../../../../../design/content/importing/import-jobs.md). This
texture design assumes that model (pipelines are job-scoped, started in the
job’s child nursery; job orchestration acquires sources, submits, collects, and
commits via emitters).

### Pipeline vs Emitter Responsibilities

- **TexturePipeline**: produces `CookedTexturePayload` (compute-only, with the
  exception of loading external texture sources), including deterministic
  placeholders when requested.
- **TextureEmitter**: ensures fallback index `0`, deduplicates by descriptor and
  SHA-256, assigns stable indices immediately, and performs all async I/O to
  `textures.data` and `textures.table`.
- **ImportSession::Finalize()**: waits for emitter I/O, writes tables, then
  writes `container.index.bin` **last**.

---

## Data Model

### WorkItem

The pipeline operates on source bytes already in memory. **Source acquisition is
not the pipeline’s job**:

- Embedded textures: importer provides `std::span<const std::byte>` plus an
  owner to keep the memory alive.
- File-backed textures: importer reads bytes via `IAsyncFileReader`.

A `WorkItem` must represent everything the legacy synchronous
`TextureImporter + CookTexture(...)` path can cook today, including
single-source textures, cubemap face sets, or pre-decoded `ScratchImage`.

```cpp
enum class FailurePolicy : uint8_t { kStrict, kPlaceholder };

struct SourceBytes {
  std::span<const std::byte> bytes;
  std::shared_ptr<const void> owner;  // Keeps bytes alive
};

using SourceContent = std::variant<SourceBytes, TextureSourceSet, ScratchImage>;

struct WorkItem {
  std::string source_id;     // Diagnostic id + decode extension hint

  // Optional file path used to resolve bytes via `IAsyncFileReader`. When the
  // `source` field already contains bytes or a decoded `ScratchImage`, leave
  // this empty. The pipeline will use the configured file reader when present.
  std::filesystem::path source_path;

  std::string texture_id;    // Canonical dedupe key (NormalizeTexturePathId /
                             // embedded:sha256)
  const void* source_key{};  // Opaque correlation (e.g. ufbx_texture*)
  TextureImportDesc desc;    // Existing type
  std::string packing_policy_id;  // "d3d12" | "tight"
  OutputFormatPolicy output_format_policy = OutputFormatPolicy::kPreserveSource;
  FailurePolicy failure_policy = FailurePolicy::kPlaceholder;
  bool equirect_to_cubemap = false;
  uint32_t cubemap_face_size = 0; // Required when equirect_to_cubemap = true
  CubeMapImageLayout cubemap_layout = CubeMapImageLayout::kUnknown;
  SourceContent source;
  std::optional<CoverageSource> coverage; // Alpha from a second image

  // Optional callbacks invoked on the import thread when a worker begins and
  // ends processing this item. Useful for telemetry and tests.
  std::function<void()> on_started;
  std::function<void()> on_finished;

  std::stop_token stop_token;
};
```

Notes:

- The pipeline **must** assign `desc.source_id = source_id` and
  `desc.stop_token = stop_token` before calling the cooker.
- `SourceBytes.owner` must keep the bytes alive across any suspension; owners
  may be empty only when storage has a guaranteed static lifetime.
- `TextureSourceSet` owns its bytes; each `TextureSource.source_id` is used for
  extension hints and diagnostics. Cubemap faces use `CubeFace` ordering.
- `packing_policy_id` is resolved with `FindPackingPolicy`. Requests refuse an
  unknown ID; one that reaches the pipeline fails the item with a
  `texture.packing_policy_unknown` error and no placeholder.
- `texture_id` canonicalization must match sync import:
  - file textures: `NormalizeTexturePathId(resolved_path)`
  - embedded textures: `"embedded:" + sha256(bytes)`
- `equirect_to_cubemap` triggers HDR panorama → cubemap conversion (single
  source only). Requires `cubemap_face_size > 0`; the conversion operates on
  RGBA32F input and uses `desc.mip_filter` as the sampling filter.
- `cubemap_layout` enables layout extraction from a single image (auto/strip/
  cross). `kUnknown` disables layout extraction. If both equirect and layout
  flags are set, equirect conversion takes precedence.
- `coverage` names a second image, such as the opacity map a model gives apart
  from its base colour, whose value replaces the alpha of a single encoded
  source: its alpha when a texel of it is not opaque, else its red, which holds
  a grey mask, turned into alpha by `mapping` (as it is, or one minus it for a
  transparency map, scaled). It is read like the source, decoded as linear data,
  and must match the source in size as a single 2D image. The coverage is
  optional: one that cannot be read, is over the source limit, does not decode,
  differs in size or accompanies another kind of source warns
  `import.texture.coverage_unused`, and the texture keeps its own alpha. A model
  gives such a texture an identity of both images and the mapping, so it cooks
  apart from the source alone.
- `output_format_policy` separates three distinct choices:
  - `kPreserveSource`: keep the decoded precision, expanded to RGBA; disable BC7
    conversion. Float stays RGBA32Float, 16-bit is stored as RGBA16UNorm, and
    8-bit as RGBA8 in the source's encoding.
  - `kMaterialPreset`: glTF/FBX role presets choose LDR storage (BC7 sRGB for
    color and linear BC7 for data), retaining the preset mip chain. HDR sources
    keep their decoded float format rather than being forced into BC7.
  - `kExplicit`: honor the requested format through the existing cooker
    validation and explicit HDR handling controls.
- Disabling texture tuning in a model import means use material presets; it does
  not mean store every decoded image as uncompressed RGBA8. Standalone texture
  imports retain source preservation when no output override was requested.

### WorkResult

```cpp
struct WorkResult {
  std::string source_id;
  std::string texture_id;
  const void* source_key{};

  std::optional<CookedTexturePayload> cooked;
  bool used_placeholder = false; // True -> caller should map to fallback texture index 0
  std::vector<ImportDiagnostic> diagnostics;

  // Per-item telemetry captured during pipeline execution (timings, IO).
  ImportWorkItemTelemetry telemetry;

  bool success = false;
};
```

Notes:

- `success` is `true` only when a cooked payload is produced.
- `used_placeholder` is `true` when the cook failed and
  `failure_policy == kPlaceholder`: `success` is `false`, no payload is
  produced, and the job maps the texture to the fallback texture. The cook
  failure is then reported as a warning, not an error.
- Importer-specific diagnostics (e.g., `"fbx.texture_decode_failed"`) are owned
  by the job/orchestrator, not the pipeline.
- Job-level failure handling maps a failed texture to the error texture index
  (`std::numeric_limits<ResourceIndexT>::max()`) and continues the job.
- `ImportWorkItemTelemetry` captures per-item timings (including any observed IO
  durations) and is populated into `WorkResult.telemetry`.

---

## Public API (Pattern)

The TexturePipeline API mirrors `BufferPipeline` and the **ResourcePipeline**
concept described in
[import jobs](../../../../../design/content/importing/import-jobs.md).

```cpp
class TexturePipeline final {
public:
  struct Config {
    size_t queue_capacity = 64;
    uint32_t worker_count = 4;

    // Optional async file reader for resolving WorkItem::source_path when
    // the submitted WorkItem does not already contain source bytes.
    observer_ptr<IAsyncFileReader> file_reader = {};

    // Optional callback to observe async I/O durations (microseconds).
    std::function<void(std::chrono::microseconds)> on_io_duration;
  };

  explicit TexturePipeline(co::ThreadPool& thread_pool, Config cfg = {});

  void Start(co::Nursery& nursery);

  // Note: `Start` must be called on the import thread; the nursery will own
  // the worker coroutines.

  [[nodiscard]] auto Submit(WorkItem item) -> co::Co<>;
  [[nodiscard]] auto TrySubmit(WorkItem item) -> bool;
  [[nodiscard]] auto Collect() -> co::Co<WorkResult>;

  void Close();

  [[nodiscard]] auto HasPending() const noexcept -> bool;
  [[nodiscard]] auto PendingCount() const noexcept -> size_t;
  [[nodiscard]] auto GetProgress() const noexcept -> PipelineProgress;

  // Queue introspection helpers (available on the import-thread):
  [[nodiscard]] auto InputQueueSize() const noexcept -> size_t;
  [[nodiscard]] auto InputQueueCapacity() const noexcept -> size_t;
  [[nodiscard]] auto OutputQueueSize() const noexcept -> size_t;
  [[nodiscard]] auto OutputQueueCapacity() const noexcept -> size_t;
};
```

---

## Worker Behavior

Workers run as coroutines on the import thread and drain the bounded input
queue. The number of worker coroutines is controlled by `Config::worker_count`
(default 4). CPU-heavy work is offloaded to the configured `co::ThreadPool`.

For each work item:

1. Invoke `WorkItem.on_started()` (if provided) on the import thread and check
   cancellation (`stop_token.stop_requested()`); if canceled, return
   `success=false` with no cooked payload.
2. Resolve packing policy with `FindPackingPolicy`; an unknown ID fails the item
   without a cook.
3. If `WorkItem::source` does not contain bytes and `WorkItem::source_path` is
   set, attempt to resolve bytes using the configured `IAsyncFileReader` and
   report I/O latency via `Config::on_io_duration` when present.
4. Build a local `TextureImportDesc`:
   - copy from `WorkItem.desc`
   - set `source_id` and `stop_token`
5. Cook using the appropriate `CookTexture(...)` overload:
   - `SourceBytes`: decode with extension hints, resolve the output-format
     policy, then call `CookTexture(ScratchImage&&, ...)`.
   - `TextureSourceSet`: `detail::DecodeSourceSet` decodes every source and
     `AssembleTexture` assembles them, then the same output-format policy is
     resolved.
   - `ScratchImage`: skip decoding and resolve the same policy before cooking.
6. On error:
   - Cancellation and an oversized source return `success=false` with no
     placeholder and no cook diagnostic.
   - If `failure_policy == kPlaceholder`, return `success = false` with
     `used_placeholder = true` and a `texture.cook_failed` warning. The
     job/orchestrator maps this to fallback texture index `0`.
   - Otherwise, return `success=false` with a `texture.cook_failed` error.
7. Invoke `WorkItem.on_finished()` (if provided) on the import thread and send
   `WorkResult` to the output queue.

No exceptions cross coroutine boundaries; all failures are reported as data.

---

## Per-Job Orchestration (No Hidden Entities)

Within a job:

1. Discover texture sources (embedded blobs and/or file paths).
2. Build `TextureImportDesc` via presets (`DetectPresetFromFilename`,
   `TextureImportPresets`) and job-level tuning.
3. Resolve `texture_id` and deduplicate **before** submission (use `source_key`
   and `texture_id` maps for embedded/file textures).
4. Acquire bytes (the importer may either acquire bytes itself and populate
   `WorkItem::source`, or pass a `source_path` and let the pipeline resolve
   bytes via the configured `IAsyncFileReader`), build `WorkItem`, and
   `co_await texture_pipeline.Submit(item)` (bounded backpressure).
5. Collect results (`Collect()` or `HasPending()` loop):
   - On success: emit via `session.TextureEmitter().Emit(...)` (index is
     stable).
   - On `used_placeholder`: add warning diagnostics and map to the fallback
     texture index `0` (no payload emission).
   - On failure: add diagnostics and map to the error texture index
     (`std::numeric_limits<ResourceIndexT>::max()`).

---

## Pipeline Stages (Legacy Cooker Parity)

These stages follow the current synchronous implementation in
`TextureCooker.cpp`.

### Stage Summary

1. **Resolve packing policy**
   - Input: `WorkItem.packing_policy_id`
   - Output: the `ITexturePackingPolicy`
   - Behavior: an unknown ID fails the item with a
     `texture.packing_policy_unknown` error

2. **Pre-decode validation**
   - Input: `TextureImportDesc`
   - Checks:
     - width/height both set or both zero
     - depth rules for non-3D textures
     - mip policy and max mip levels
     - HDR intent vs output format
     - BC7 quality vs output format

3. **Resolve source bytes (optional)**
   - Input: `WorkItem.source_path` + configured `IAsyncFileReader`
   - Behavior: when the submitted `WorkItem.source` does not already contain
     bytes or decoded images, the pipeline will attempt to read the file at
     `source_path` using the configured file reader. IO latency may be reported
     via `Config::on_io_duration`. This step is a read-only convenience for
     imports that submit file paths instead of pre-acquired bytes.

4. **Decode**
   - Input: bytes + `DecodeOptions`
   - Options:
     - `flip_y_on_decode`
     - `force_rgba_on_decode`
     - `extension_hint` from `source_id` or per-face `TextureSource.source_id`
   - Formats, detected from the leading bytes: OpenEXR (tinyexr), Radiance HDR,
     PNG (libspng), WebP still images (libwebp), KTX2 compressed with Basis
     Universal (libktx, base level transcoded to RGBA8), DDS with BC1 to BC5 or
     32-bit RGBA (base level decoded to RGBA8, BC5's blue reconstructed as a
     normal's z), and the other stb_image formats. Other KTX2 and DDS encodings,
     their arrays, cube maps and volumes, and animated WebP are refused.
   - Output: `ScratchImage` at the source's precision. 8-bit images decode to
     R8, RG8 or RGBA8; 16-bit PNG, PSD and PNM images to R16, RG16 or RGBA16
     UNorm; EXR and Radiance images to RGBA32Float. A grey PNG's tRNS
     transparency becomes its alpha. Only a float decode is HDR: the cook
     decides HDR from the decoded format, never from the output format or the
     file's extension.

5. **(Single-source only) Cubemap transforms**
   - **Equirectangular → cube**: expand the decode to RGBA, validate ~2:1
     aspect, convert to cubemap faces using `EquirectToCubeOptions` and
     `desc.mip_filter` as the sampling filter. The faces keep the panorama's
     precision: RGBA8, RGBA16UNorm or RGBA32Float.
   - **Layout extraction**: when `cubemap_layout != kUnknown`, extract faces
     from a single layout image (auto/strip/cross). Validation includes layout
     detection and face size.

6. **(Multi-source only) Assemble subresources**
   - Input: decoded sources mapped by `SubresourceId`
   - Output: assembled `ScratchImage`, from `AssembleTexture`, the one assembler
     of 2D textures and arrays, cube maps and cube arrays, and volumes, each
     with or without pre-authored mips.
   - Every layer, mip and depth slice up to the largest given is filled exactly
     once; each mip has its mip-0 extent halved. A `kTexture2D` request with
     more than one layer becomes a `kTexture2DArray`.
   - Cube faces are authored in the Direct3D layout and stored mirrored, as
     `AssembleCubeFromFaces` describes.

7. **Post-decode validation**
   - Input: `TextureImportDesc` + decoded meta
   - Checks: non-zero dimensions, explicit dimension match, and
     `TextureImportDesc::Validate()` on resolved shape

8. **Convert to working format**
   - Grey expands to RGBA; 16-bit UNorm converts to RGBA32Float, so the stages
     process it without losing precision. The working formats are RGBA8 and
     RGBA32Float; any other decode is `kUnsupportedFormat`.
   - Whether the source is HDR is decided before this conversion, from the
     decoded format, so a 16-bit source is never treated as HDR.

9. **Apply content processing**
   - HDR handling:
     - `kTonemapAuto`: auto bake HDR→LDR (uses `exposure_ev`)
     - `kError`: only bake if `bake_hdr_to_ldr` is true, otherwise error later
     - `kKeepFloat`: force float output for HDR input (override to RGBA32F,
       disable BC7, and skip baking).
   - Normal maps: `intent == kNormalTS` → `flip_normal_green` turns a green-up
     map green-down, the engine's convention (`space::texture` in
     `Oxygen/Core/Constants.h`). Model imports set it from the source: every
     glTF map, and FBX maps from green-up authoring applications.

10. **Generate mips**
    - `MipPolicy::kNone`, `kFullChain`, or `kMaxCount`
    - Normal maps use specialized mips; 3D textures use 3D mip generator
    - `mip_filter` selects the kernel; color mip filtering uses linear light

11. **Convert to output format / compress**
    - Supported formats: `kTextureOutputFormats` in `TextureImportTypes.h`, the
      one table the parser, the schemas, the ImportTool help, validation and the
      DemoShell follow:
      - `Format::kR8UNorm`, `Format::kRG8UNorm`
      - `Format::kR16UNorm`, `Format::kRG16UNorm`, `Format::kRGBA16UNorm`
      - `Format::kRGBA8UNorm`, `Format::kRGBA8UNormSRGB`
      - `Format::kRGBA16Float`, `Format::kRGBA32Float`
      - `Format::kBC7UNorm`, `Format::kBC7UNormSRGB`
    - Any other format is `kOutputFormatInvalid`
    - BC7 path converts float → RGBA8 first if needed
    - HDR → LDR mismatch yields `kHdrRequiresFloatFormat` unless baked earlier
      (except when `HdrHandling::kKeepFloat` overrides output to float)
    - sRGB reinterpretation: if storage is RGBA8/BC7, requested sRGB variant is
      preserved in the final descriptor

12. **Pack subresources**
    - Compute layouts via `ComputeSubresourceLayouts(meta, policy)`
    - **Ordering requirement**: layer-major (array layer outer, mip inner)
    - Use policy alignment for row pitch and subresource offsets

13. **Build final payload**
    - `TexturePayloadHeader` (20 bytes) + `SubresourceLayout[]` + aligned data
    - `data_offset_bytes = AlignSubresourceOffset(layouts_offset + layouts_bytes)`
    - `content_hash` is the SHA-256 over the full payload as stored, computed on
      the ThreadPool; the header carries no hash

14. **Return cooked result**
    - `CookedTexturePayload.desc` includes shape, mip count, final format,
      `packing_policy_id`, and `content_hash`
    - `payload` contains the complete PAK v7 payload
    - `layouts` mirrors the packed subresource layouts

### Cancellation Observability

`TextureImportDesc::stop_token` is checked throughout the cooker and the BC7
encoder. The pipeline must wire the job’s stop token into the descriptor.

---

## Cooked Output Contract (PAK v7)

The pipeline must produce payload bytes identical to the sync cooker.

### `textures.data` Payload Layout

```text
TexturePayloadHeader (20 bytes, magic "OTX1")
SubresourceLayout[subresource_count] (12 bytes each)
[padding to data_offset_bytes]
Subresource data (layer-major order)
```

- `subresource_count = array_layers * mip_levels`
- `layouts_offset_bytes` is typically `sizeof(TexturePayloadHeader)` (20)
- `data_offset_bytes` is aligned via `policy.AlignSubresourceOffset(...)`

### `textures.table` Entry (Emitter Conversion)

`TextureEmitter::Emit()` converts `CookedTexturePayload` into
`data::pak::core::TextureResourceDesc` using its internal descriptor conversion:

- `compression_type = 7` for BC7, `0` otherwise
- `alignment = data::TextureResource::kDataAlignment` (256) for every packing
  policy; the loader refuses any other value
- `size_bytes = payload.size()`
- `content_hash` is the payload's SHA-256 computed by the pipeline on the
  ThreadPool (`TextureResourceDesc::content_hash`, a `ContentHashDigest`)

### Data File Alignment

Emitter offsets in `textures.data` are reserved with `util::kRowPitchAlignment`
(256 bytes) regardless of packing policy.

### Dedup Signature

`TextureEmitter` refuses a payload without a SHA-256 and deduplicates by the
whole emitted `TextureResourceDesc` row: a texture whose row matches an existing
row in every field but its data offset, `content_hash` included, reuses that
row.

### Placeholder Contract

Placeholder policy maps to the fallback texture index `0`. The fallback payload
is created by `TextureEmitter` and reused across all failures.

---

## Feature Parity With Legacy Synchronous Import

### Parity Owned by the Pipeline (Cooker Parity)

- Decode options: `flip_y_on_decode`, `force_rgba_on_decode`, extension hints
- Pre/post validation rules (dimension pairing, depth/type, mip policy, BC7)
- HDR handling: `kTonemapAuto`, `kError` behavior, `exposure_ev` usage
- Normal map handling: `flip_normal_green`, normal-map mip generation
- Mip policies and filter kernels, with linear-light color filtering
- Output formats: R8, RG8, R16, RG16, RGBA16, RGBA8 (linear/sRGB), RGBA16F,
  RGBA32F, BC7 (linear/sRGB)
- sRGB reinterpretation for RGBA8/BC7 when the storage is bit-identical
- Packing policy alignment and layer-major subresource ordering
- Payload header/layout format and `content_hash` calculation (full SHA-256) are
  performed on the ThreadPool
- Multi-source cooking: cubemaps and 2D arrays with pre-authored mips
- Single-source cubemap transforms: equirect → cube and layout extraction
- Placeholder generation (when enabled) matches sync path exactly

### Parity Owned by the Importer/Orchestrator (Importer Parity)

- Preset auto-detection (`DetectPresetFromFilename`) and `TextureImportPresets`
- `TextureImportDesc` construction from presets and tuning
- File and embedded texture resolution:
  - `ResolveFileTexture`, `TextureIdString`, `NormalizeTexturePathId`
  - embedded `texture_id = "embedded:" + sha256(bytes)`
- Cubemap face discovery by naming convention and `TextureSourceSet.AddCubeFace`
- Use `FailurePolicy::kPlaceholder` for scene imports and emit warnings with the
  same diagnostic codes as the sync importer
- Dedup before submission via `texture_id`/`source_key` maps (job-scoped only;
  global dedupe is deferred to the packer)

### Known Async Gaps (Must Be Closed for Parity)

- (none for texture assembly; volume depth-slice assembly is supported).

---

## Separation of Concerns (AsyncImporter vs Pipeline vs Emitter vs Importers)

- `detail::AsyncImporter`:
  - owns the import-thread nursery and shared infrastructure
- Format importer (FBX/GLB/etc):
  - discovers textures, presets, and intent
  - resolves sources (embedded vs file-backed; cubemap face resolution)
  - builds `WorkItem`s (including `output_format_policy`)
  - maps results back to materials and emits diagnostics
- `TexturePipeline`:
  - compute-only cook (`CookTexture(...)` overloads)
  - may perform async reads of `WorkItem::source_path` when configured with an
    `IAsyncFileReader` (reads only)
  - never writes output files and never calls emitters
- `TextureEmitter`:
  - ensures fallback index `0`
  - deduplicates by descriptor and SHA-256
  - writes `textures.data` and `textures.table`

### Single-writer rule

Only the job’s commit path mutates emission state:

- `TextureEmitter` is mutated only by the commit path.
- Importer-side maps (dedup, material readiness) are mutated only by the commit
  path.

---

## Cancellation Semantics

Cancellation semantics are defined in the parent design under **Cancellation
Design**. Texture-specific requirements:

- Pipelines do not provide a direct cancel API; cancellation is expressed by
  cancelling the job nursery and by checking per-item `stop_token` values.
- Wire `WorkItem.stop_token` into `TextureImportDesc::stop_token`.
- Cancellation returns `success=false` and **does not** emit placeholders.

---

## Backpressure and Memory Safety

The bounded input queue is the primary backpressure mechanism:

- Read bytes for one texture.
- Immediately `co_await pipeline.Submit(...)`.
- Only then proceed to the next texture.

---

## Progress Reporting

The pipeline is UI-agnostic.

- `GetProgress()` returns `PipelineProgress`
  (submitted/completed/failed/in_flight).
- Queue introspection helpers (`InputQueueSize`, `InputQueueCapacity`,
  `OutputQueueSize`, `OutputQueueCapacity`) are available on the import thread
  for realtime UI feedback.
- The job orchestrator converts pipeline progress into `ImportProgress`.
- Diagnostics are forwarded incrementally as results are collected.

---

## Robustness Rules (Do Not Violate)

1. Pipeline never writes output files.
2. Pipeline never calls `TextureEmitter`.
3. Only the job’s commit path mutates emission/dedup state.
4. All heavyweight work runs on `co::ThreadPool`.
5. Errors cross boundaries as data (`ImportDiagnostic`), not exceptions.
6. Bounded channels are mandatory.
7. The pipeline may perform file reads only when configured with an
   `IAsyncFileReader`; such IO must be read-only and limited to resolving
   `WorkItem::source_path`.
8. Placeholder policy maps to fallback texture index `0` (no payload emitted).
9. Payload headers/layouts must conform to PAK v7 (`TexturePayloadHeader`).

---

## See Also

- [importing content](../../../../../design/content/importing/README.md)
- `src/Oxygen/Cooker/Import/Internal/Pipelines/TexturePipeline.*` (pipeline)
- `src/Oxygen/Cooker/Import/Internal/Emitters/TextureEmitter.*` (I/O + indices)
- `src/Oxygen/Cooker/Import/Internal/TextureCooker.*` (cooking stages)
- `src/Oxygen/Cooker/Import/TextureSourceAssembly.*` (assembly)
