# EnvironmentLightingService LLD

**Phase:** 4D **Deliverable:** D.12 **Status:** `in_progress`

Read: [evaluation contracts](#atmosphere-and-fog-evaluation-contracts),
[radiance publication](#radiance-resource-publication-for-exposure-qualification),
[exposure domains](#exposure-domain-migration-contract).

## Atmosphere and fog evaluation contracts

[VX-IBL-01.S8](../../plan/vortex/VX-IBL-01/README.md#s8--atmosphere-and-fog-correctness)
owns delivery and regression coverage for these seven contracts.

- The minus-sign HG helper takes the cosine between incident propagation and
  outgoing propagation. With directions toward the camera and light, pass their
  negated dot product. Positive g concentrates scattering toward the light as
  viewed by the camera. Do not change another helper's convention implicitly.
- Distant-sky illumination preserves explicit Primary/Secondary slot
  participation. Apply the shared sky/aerial RGB factor to light illuminance and
  the sky-only RGB factor to the integrated result, each once. Integrate a
  two-dimensional, equal-area sphere distribution with the existing fixed 64-ray
  budget. The 8×8 cell centers cancel first moments without a random stream;
  UE5.7’s fixed-seed stratified pattern is the comparison reference.
- Camera AP samples distance from the same ray origin as its volume producer:
  the camera for perspective, the reconstructed per-pixel near plane for
  orthographic. Scattering strength multiplies added radiance only; zero
  strength preserves extinction.
- Atmosphere holdout suppresses main-view atmosphere and disk radiance,
  retaining extinction and premultiplied coverage `1-T_atmosphere`. Independent
  height fog keeps its own controls: composition yields `L_fog` with coverage
  `1-T_fog*T_atmosphere`. AP retains transmittance while suppressing
  inscattering. Fog's own holdout zeros its visible sky/geometry RGB while
  retaining extinction; sky/fog evaluation in reflection and real-time sky
  captures ignores holdout. Captured IBL remains lit. Ordinary non-holdout sky
  remains opaque; this uses existing scene-color blending rather than
  introducing a global alpha mode.

UE5.7 source references, relative to `F:/Epic Games/UE_5.7/Engine`:
`Shaders/Private/ParticipatingMediaCommon.ush:91` uses the plus-sign HG
convention; `VolumetricFog.usf:888` must be interpreted with that convention.
`SkyAtmosphere.usf:1437` applies the shared luminance factor, and
`Source/Runtime/Renderer/Private/SkyAtmosphereRendering.cpp:1144` generates
fixed-seed 8×8 stratified sphere directions. `SkyAtmosphere.usf:865–900,1668`
defines enabled holdout radiance/coverage and AP extinction behavior;
`HeightFogCommon.ush:378` retains extinction for independently held-out height
fog. Oxygen's orthographic distance follows its own producer's near-plane
origin; UE's translated-world expression in `SkyAtmosphereCommon.ush:59` is not
an interchangeable formula.

## V0.1 Production Extension

[Editor V0.1 rendering](editor-rendering.md) defines the canonical per-light
None/Primary/Secondary assignment and independent direct/ shadowed contribution.
The [captured-sky companion](captured-sky-ibl.md) defines complete products and
Stage-13/forward indirect ownership. Older Sun abstractions, role fallbacks,
preset examples and incomplete IBL status below are historical
design/implementation baselines where they conflict with this extension. They
are not alternate authoring/runtime authorities. Preserve historical VTX
evidence and unrelated engine fog-family obligations at their recorded scope.

## Radiance resource publication for exposure qualification

The existing per-view publication retains submitted sky-view, aerial-perspective
and integrated-fog texture leases alongside their shader descriptors.
`InspectViewRadianceResources` exposes those resources to SceneRenderer's HDR
reference checks. Required flags describe authored view participation and remain
set when an expected producer is unavailable; callers must not infer absence of
a requirement from an invalid descriptor.

The three producers observe command-list submission before publishing their
resource and success state. Recording/submission failures retire newly
registered textures through the existing frame reclaimer. A failed fog dispatch
does not replace the previous temporal history. These rules establish resource
availability; FP16 pre-store and cumulative error checks are separate
requirements owned by
[SceneTextures](scene-textures.md#per-view-fp16-suitability).

## Exposure-domain migration contract

The [HDR inventory](scene-textures.md#exposure-hdr-domain-and-format-inventory)
is the authoritative product/format checklist for the exposure delivery.
Canonical transmittance, unit-illuminance multiple scattering and static IBL
resource normalization are independent of view exposure. Sky-view LUT, camera AP
and volumetric-fog radiance carry frame-pinned P/generation and support the two
HDR formats. Migrate atmosphere producers and Sky/AerialPerspective consumers
together, removing old GetExposure/inverse-exposure cancellation.

The shared transmittance and unit-illuminance multiple-scattering textures use
RGBA32F in both view modes (approved 2026-09-18). This preserves tiny generated
transfers before physical illumination amplifies them; view pre-exposure cannot
recover a coefficient already rounded to zero. Allocation count, cache ownership
and P independence are unchanged. At default dimensions the increase is 136 KiB
of raw texels per retained cache generation; allocation alignment is separate.
Per-view sky/AP/fog/resolved-radiance format selection remains conditional.

Fog added RGB uses P; attenuation/transmittance remains unchanged. Reprojected
volumetric RGB converts by P_current/P_stored before interpolation, preserving
alpha. Resource identity includes compatible format and domain metadata; resize
recreates products without resetting global exposure. Static cubemap CPU
processing retains its existing source_radiance_scale and qualifies the actual
half upload, including dark required signals, rather than only avoiding maximum
overflow. Dynamic capture work retains its existing owning scope.

Static-sky CPU processing now qualifies the generated mip chain before upload.
It retains the existing source normalization and evaluates decoded binary16
values against half the image budget, including the supported maximum displayed
gain, plus the half-margin luminance tolerance. This canonical resource check
does not use a view's P. Insignificant components can remain half precision;
loss that can become visible selects RGBA32F for the processed cubemap. Texture
format, upload element size/pitches and SRV format follow the same decision.
Nonfinite or negative input radiance and nonfinite generated products are
reported as processing failures; diffuse SH retains its FP32 representation.

The qualifier records the maximum authored sky intensity allowed by those
half-upload bounds. The current processed-cubemap consumer applies that
intensity through published `radiance_scale`; diffuse SH remains a separate FP32
product. An intensity edit within the bound reuses the product. Crossing the
bound invalidates the half product before publication and regenerates from the
original FP32 source with FP32 storage, even when source key/revision are
unchanged. Promotion is retained for that source key when intensity falls again,
avoiding repeated uploads during intensity animation. Source normalization is
unchanged.

The active sky/AP producers and consumers now keep their radiance in the same P
domain. Sky sphere radiance is multiplied by P at its SceneColor write;
atmosphere LUT radiance and solar-disk radiance are not divided back out or
silently capped to FP16/FP10 maxima. Height/local fog scale added RGB only.
Volumetric-fog history retains the producing frame record and pins that record
for current readers; reprojection multiplies stored RGB by P_current/P_stored
before blending. Both fog-volume readers validate the texture descriptor domain
(the distant-sky SH buffer still uses the buffer-SRV domain).

Scene rendering conservatively retains FP32 while product eligibility/status
integration is incomplete. This avoids treating successful metering as proof of
representability; it is not completion of the required FP16 return policy.

Every active high-range producer participates in pre-store range/eligibility
checks; upgrading SceneColor after an AP/fog/sky overflow cannot repair it.
Eligibility belongs to each view even when gain is borrowed. Format retention
does not repeatedly reset exposure. Environment resource retirement uses the
existing leases/fences and includes outstanding history/readback readers.
Registry removal, descriptor release and resource destruction retire together
through the graphics deferred reclaimer. A same-frame offscreen reset can occur
while earlier views are queued; it must not return sky-view, AP, fog, cached
atmosphere/IBL or local-fog descriptor indices to the allocator immediately. No
queue-idle wait is added to environment cleanup. Ordinary engine-frame queue
flushing does not make these same-frame replacement paths safe. Actual view
retirement reaches the fog owner through SceneRenderer and
EnvironmentLightingService. It erases that view's fog-history entry and retires
the volume, descriptors and stored exposure lease through the existing fence
path. Registered inactive views retain history until actual retirement.
Stateless views and views with temporal reprojection disabled keep no persistent
history entry; their current volumes and exposure readers remain frame-retained
until GPU consumers finish. Unpublished fog allocations also retire on failure.

Fog volume texels represent fixed cell centers. Reconstruct history positions
from `dispatch_id + 0.5`, independently of current Halton offsets. The inverse
log-depth mapping already returns that center coordinate; normalize it by the
grid depth without adding another half cell. The integrated path length and near
fade use the same fixed endpoint. Jitter varies media and lighting samples
within the cell; it must not change the represented depth or the integration
domain. A static XYZ-gradient history must reproduce its texels, and homogeneous
media must preserve transmittance across jitter offsets. This contract does not
claim completion of the separate volumetric-fog parity work below.

Local-fog culling and composition transient constants reset at the environment
service's frame boundary, once for the frame slot. Every view appends its own
allocation during recording. Per-view recording must not retire descriptors
referenced by earlier queued views; the last view is not a GPU-completion fence.

## Current Implementation Status

This LLD is the continuation document for the active environment lane. It is not
a completion record.

Current code contains substantial sky/atmosphere implementation:

- authored atmosphere state and Vortex runtime atmosphere models
- dual atmosphere-light slot resolution
- transmittance, multi-scattering, sky-view, camera aerial-perspective, and
  distant sky-light LUT passes
- Stage-15 sky/atmosphere rendering
- stable below-horizon sky handling on the active path

Current fog implementation is **not satisfactory** and must remain `in_progress`
until the parity contract in this document is implemented and validated. This
applies to:

- exponential height fog
- local fog volumes
- volumetric fog
- fog / sky-atmosphere coupling
- fog / sky-light and fog / direct-light coupling

No phase, task, or feature in the fog family may be described as complete until
code exists, this LLD reflects the implemented scope, and validation evidence is
recorded against the UE5.7 references listed below.

## UE5.7 References For This LLD

Environment implementation and validation must be checked against the relevant
UE5.7 renderer and shader families, including:

- `Renderer\Private\SkyAtmosphereRendering.cpp`
- `Renderer\Private\FogRendering.cpp`
- `Renderer\Private\VolumetricFog.cpp`
- `Renderer\Private\LocalFogVolumeRendering.h`
- `Renderer\Private\LocalFogVolumeRendering.cpp`
- `Engine\Private\Components\SkyAtmosphereComponent.cpp`
- `Engine\Private\Components\ExponentialHeightFogComponent.cpp`
- `Engine\Private\Components\DirectionalLightComponent.cpp`
- `Engine\Public\Rendering\SkyAtmosphereCommonData.cpp`
- `Shaders\Private\SkyAtmosphere.usf`
- `Shaders\Private\SkyAtmosphereCommon.ush`
- `Shaders\Private\HeightFogCommon.ush`
- `Shaders\Private\LocalFogVolumes\LocalFogVolumeCommon.ush`
- `Shaders\Private\LocalFogVolumes\LocalFogVolumeTiledCulling.usf`
- `Shaders\Private\LocalFogVolumes\LocalFogVolumeSplat.usf`
- UE volumetric fog shader families used by `ComputeVolumetricFog(...)`

## Sky / Below-Horizon Design Invariants

The standalone below-horizon remediation scope has been absorbed into this LLD.
The active Vortex sky path is stable enough that the design no longer needs a
separate implementation-remediation document, but the following invariants
remain non-negotiable:

1. Raw atmosphere-light directions remain unclamped.
2. The authored horizon floor is only `TransmittanceMinLightElevationAngle`, and
   its UE5.7-aligned default is `-90.0` degrees.
3. The transmittance LUT spans the full `mu in [-1, 1]` domain and does not bake
   planet occlusion.
4. Planet/ground occlusion is reintroduced analytically only at consumers that
   need it, such as sky/sun-disk and direct-light transmittance paths. For
   radius `r`, radial height `h >= r` and normalized light direction, the
   horizon cosine is `-sqrt((h - r) * (h + r)) / h`. Inward rays at or below
   that horizon are occluded; points inside the planet are occluded. The
   factored FP32 test avoids false positive exit distances from subtracting
   nearly equal quadratic roots at ground level. Outward surface rays stay lit
   without a shadow bias or an artificial altitude offset. See
   [ray/sphere precision](https://research.nvidia.com/publication/2019-03_precision-improvements-raysphere-intersection).
5. Sky-view LUT parameterization keeps the UE-style split-horizon mapping and
   sub-texel sky-view seam guard.
6. Camera aerial-perspective voxels behind or below the horizon preserve the
   mirrored tangent-point reconstruction.
7. The sky camera is snapped above the virtual planet surface using the 1-meter
   `PLANET_RADIUS_OFFSET`-style safety behavior.
8. Active LUT builders keep the UE5.7 deterministic sample-offset behavior; do
   not add per-frame jitter to sky-view, camera-aerial, transmittance,
   multi-scattering, or distant-sky-light LUT builders.
9. Fog composes over far-depth sky pixels as UE5.7 does: its height-fog pass
   covers every pixel, and the local-fog splat traces the view ray past every
   volume. In Vortex the sky pass owns that far-background path: it composes the
   whole integrated volumetric-fog column in front of analytic height fog, which
   starts where the volume ends along the ray. The local-fog compose pass traces
   sky pixels past every volume.

These are design constraints, not optional implementation notes. Future sky,
fog, lighting, and local-media changes must preserve them.

## Fog UE5.7 Parity Contract

Fog is part of the approved Phase 4D parity scope and is not accepted as
complete in the current implementation. The target is precise UE5.7-informed
parity, not a reduced haze approximation.

### Exponential Height Fog

The height-fog path must match the UE5.7 `ExponentialHeightFog` behavior for:

- primary and secondary exponential fog layers
- fog density, height falloff, and height offset
- start distance, end distance, cutoff distance, and max opacity
- fog inscattering luminance
- cubemap inscattering, cubemap angle, texture tint, and near/far cubemap
  blending distances
- directional inscattering luminance, exponent, and start distance
- sky-atmosphere ambient contribution color scale
- support for the project-level sky-atmosphere-affects-height-fog behavior
- holdout, main-pass visibility, reflection-capture visibility, and
  real-time-sky-capture visibility semantics
- optional consumption of volumetric fog / integrated light-scattering products
  when the volumetric path is active

The shader implementation must be a real height-fog shader family with shared
fog math, not a hard-coded depth/height color blend. It must produce correct fog
color and transmittance for opaque scene color, sky-background exclusion,
translucent consumers where applicable, and capture views.

### Local Fog Volumes

The local-fog path must match the UE5.7 local-fog volume model for:

- node-attached authored local volumes
- per-view gather, deterministic sorting, capping, and GPU packing
- tile-frustum classification before HZB occlusion
- mandatory Stage-5 Screen HZB consumption with sub-viewport-safe view-rect
  mapping
- analytical local-media integral using radial and height terms
- Henyey-Greenstein phase through authored `PhaseG`
- albedo, emissive, directional-light, and sky-light scattering
- atmosphere-aware directional-light color/transmittance
- Stage-15 dedicated local-fog composition/splat path
- composition over far-depth sky pixels, traced past every volume
- injection into volumetric fog when volumetric fog is enabled

If height fog or volumetric fog is missing, local fog remains incomplete; the
missing upstream path is a parity blocker, not an accepted simplification.

### Volumetric Fog

The volumetric-fog path must match the UE5.7 froxel model for:

- froxel grid allocation driven by view resolution, depth distribution, view
  distance, start distance, and scalability policy
- scattering distribution, albedo, emissive, extinction scale, distance, start
  distance, near fade, and static-lighting scattering intensity
- light injection from atmosphere lights, local lights, sky light, and shadowed
  lighting products where supported by the Vortex phase
- local-fog injection when enabled
- temporal reprojection with valid history ownership and rejection rules
- final integration to an `IntegratedLightScattering`-style product consumed by
  height fog, translucency, and later environment consumers
- `override_light_colors_with_fog_inscattering_colors` behavior
- explicit limitations where UE5.7 itself does not match analytic height fog
  behavior

Data-only volumetric-fog models do not satisfy this contract. The contract
requires shader families, resources, history, publication, and capture/runtime
validation.

Current Vortex status: a first integrated-light-scattering runtime path exists
for authored/requested volumetric fog. It allocates a 3D product, dispatches a
Stage-14 compute pass, publishes SRV/static binding validity, and lets the
Stage-15 fog and sky passes consume the product; the sky pass applies the whole
integrated column to far-depth pixels. Stage 14 runs in two dispatches as in
UE5.7: light scattering per froxel (each slice's own in-scattered luminance and
transmittance over its segment of the view ray, blended with the reprojected
history), then a final integration that walks each froxel column front to back
into the integrated product. The light-scattering texture and its history are
FP32, so reprojection carries no storage error; only the integrated product may
narrow to FP16, and its store bounds are certified there against the exact FP32
accumulation. The Stage-14 compute path also has a first UE5.7-shaped
logarithmic froxel-depth distribution and primary directional CSM shadow
sampling path. This is a partial implementation path, not full UE5.7
volumetric-fog parity: full media/local/sky-light injection, local-fog
injection, temporal history, volumetric shadow artifact proof, and city-scale
capture/analyzer proof remain required.

## 1. Scope and Intent

### 1.1 Goal

Define the full Vortex environment-family design across the approved scope:

- sky atmosphere
- aerial perspective
- exponential height fog
- local fog volumes
- volumetric fog
- sky-light coupling
- dual atmosphere-light support

Explicitly excluded from this design/program:

- volumetric clouds
- heterogeneous volumes

### 1.2 What This Document Must Enable

This document is written so a junior engineer can implement the feature set
without making hidden architecture decisions. It therefore covers:

- authored data ownership in `src/Oxygen/Scene`
- serialized data ownership in `src/Oxygen/Data`
- runtime/application ownership in `Examples/DemoShell`
- renderer ownership in `src/Oxygen/Vortex`
- verification responsibilities

## 2. Architectural Position

### 2.1 Family Ownership

`EnvironmentLightingService` is the renderer-family owner for:

1. atmosphere state translation
2. atmosphere/fog/light environment products
3. stage execution for Stage 14 and Stage 15 environment work

It is **not** the owner of authored scene data. Scene authoring lives in
`src/Oxygen/Scene`, and serialized authoring lives in `src/Oxygen/Data`.

### 2.2 Stage Mapping

Vortex keeps the fixed 23-stage frame structure.

Environment-family execution is split as follows:

- **pre-stage family preparation**
  - update persistent LUTs and capture products
  - prepare per-view atmosphere resources
  - prepare local-fog and volumetric-fog per-view data
- **Stage 14**
  - volumetric-media preparation and execution
  - local fog volume culling through mandatory Screen HZB-backed tiled
    classification and optional injection
  - volumetric fog froxel integration
- **Stage 15**
  - sky-atmosphere rendering
  - height-fog composition
  - local-fog-volume composition when not injection-only
  - final environment-family fog-over-scene composition

### 2.3 Boundary Rules

- Stage 12 remains direct-lighting only.
- Stage 13 evaluates environment diffuse/specular lighting. Broader reflection
  and AO production remain future work under the same owner.
- Stage 14 and Stage 15 are both owned by the Environment family.
- Sky-light coupling required by atmosphere/fog/local-volumetric media is part
  of the Environment family; surface evaluation belongs to Stage 13.
- Clouds remain excluded; this document must not silently pull them into scope.

## 3. Environment Feature Summary

The environment family implements:

- Sky atmosphere as a physical parameter model with:
  - Rayleigh, Mie, and ozone absorption layers
  - planet geometry and ground albedo
  - configurable multi-scattering
- Multiple atmosphere products:
  - transmittance LUT
  - multi-scattering LUT
  - sky-view LUT
  - camera aerial-perspective volume
  - distant sky-light LUT
- **Two** atmosphere-light slots in the view uniform buffer.
- Height fog with:
  - two fog layers
  - directional inscattering
  - cubemap inscattering
  - sky-atmosphere contribution
  - volumetric-fog coupling
- Local fog volumes as a separate authored and rendered system with:
  - per-instance transforms
  - depth/HZB-aware tiled culling
  - analytic local media evaluation
  - directional-light and sky-light scattering
- Volumetric fog as a froxel system with temporal reprojection and light
  injection.
- Sky-light coupling through distant-sky-light products, view uniforms, and
  volumetric/local-fog shading.

## 4. Authoring Model in `src/Oxygen/Scene`

This section defines the authored source of truth. The renderer must consume
these scene-authored objects; it must not invent equivalent hidden state.

### 4.1 Scene-Global vs Spatially Local Split

The current `SceneEnvironment` design is scene-global:

- `SceneEnvironment` is a standalone composition
- it hosts `EnvironmentSystem` components
- it is suitable for scene-global environment systems

This remains correct for:

- `Sun`
- `SkyAtmosphere`
- `Fog`
- `SkyLight`
- `SkySphere`
- `VolumetricClouds`
- `PostProcessVolume`

It is **not** correct for local fog volumes, because local fog volumes are:

- spatially local
- multiple per scene
- transform-driven
- individually sorted and culled

### 4.2 Required Scene Types

#### 4.2.1 `scene::environment::SkyAtmosphere`

`SkyAtmosphere` is the authored source of truth for the physical atmosphere. The
current code already carries much of this surface; this section is the contract
it must continue to satisfy as implementation proceeds.

Required authored fields:

- `transform_mode`
- `planet_anchor_position_ws`
- `planet_radius_m`
- `atmosphere_height_m`
- `ground_albedo_rgb`
- `rayleigh_scattering_rgb`
- `rayleigh_scale_height_m`
- `mie_scattering_rgb`
- `mie_absorption_rgb`
- `mie_scale_height_m`
- `mie_anisotropy`
- `ozone_absorption_rgb`
- `ozone_density_profile`
- `multi_scattering_factor`
- `sky_luminance_factor_rgb`
- `sky_and_aerial_perspective_luminance_factor_rgb`
- `aerial_perspective_distance_scale`
- `aerial_scattering_strength`
- `aerial_perspective_start_depth_m`
- `height_fog_contribution`
- `trace_sample_count_scale`
- `transmittance_min_light_elevation_deg`
- `sun_disk_enabled`
- `holdout`
- `render_in_main_pass`

Authoring file:

- [SkyAtmosphere.h](/F:/projects/DroidNet/projects/Oxygen.Engine/src/Oxygen/Scene/Environment/SkyAtmosphere.h)

Naming note:

- design name `ozone_absorption_rgb` maps to the current field `absorption_rgb_`
- design name `ozone_density_profile` maps to the current field `ozone_density_`

Do **not** add duplicate authored fields for these; rename or document the
existing fields during implementation.

#### 4.2.2 `scene::environment::Fog`

`Fog` is the authored source for analytic height fog and volumetric-fog
controls. The current implementation is not accepted as parity-complete; this
section defines the authoring surface that the renderer must consume.

`FogModel` cannot remain authoritative in its current meaning because volumetric
fog is not an alternative to height fog — it is an additional system that
coexists with height fog. The design therefore chooses:

- keep `FogModel` only as a **legacy compatibility input**
- make the canonical runtime meaning:
  - `enable_height_fog`
  - `enable_volumetric_fog`

Migration rule:

- legacy `kExponentialHeight` -> `enable_height_fog=true`,
  `enable_volumetric_fog=false`
- legacy `kVolumetric` -> `enable_height_fog=true`, `enable_volumetric_fog=true`

The widened `Fog` component must therefore not treat volumetric fog as mutually
exclusive with exponential height fog.

Required authored fields:

- `enabled`
- legacy compatibility only:
  - `model`
- canonical runtime flags:
  - `enable_height_fog`
  - `enable_volumetric_fog`
- primary fog layer:
  - `fog_density`
  - `fog_height_falloff`
  - `fog_height_offset`
- secondary fog layer:
  - `second_fog_density`
  - `second_fog_height_falloff`
  - `second_fog_height_offset`
- `fog_inscattering_luminance`
- `sky_atmosphere_ambient_contribution_color_scale`
- `inscattering_color_cubemap_resource`
- `inscattering_color_cubemap_angle`
- `inscattering_texture_tint`
- `fully_directional_inscattering_color_distance`
- `non_directional_inscattering_color_distance`
- `directional_inscattering_luminance`
- `directional_inscattering_exponent`
- `directional_inscattering_start_distance`
- `fog_max_opacity`
- `start_distance`
- `end_distance`
- `fog_cutoff_distance`
- volumetric fog settings:
  - `volumetric_fog_scattering_distribution`
  - `volumetric_fog_albedo`
  - `volumetric_fog_emissive`
  - `volumetric_fog_extinction_scale`
  - `volumetric_fog_distance`
  - `volumetric_fog_start_distance`
  - `volumetric_fog_near_fade_in_distance`
  - `volumetric_fog_static_lighting_scattering_intensity`
  - `override_light_colors_with_fog_inscattering_colors`
- visibility flags:
  - `holdout`
  - `render_in_main_pass`
  - `visible_in_reflection_captures`
  - `visible_in_real_time_sky_captures`

Authoring file:

- [Fog.h](/F:/projects/DroidNet/projects/Oxygen.Engine/src/Oxygen/Scene/Environment/Fog.h)

Both systems describe one medium. Volumetric fog covers view depths up to its
distance; the composite excludes analytic height fog from that range along each
ray (distance divided by the ray's view-depth ratio, as UE's exclude distance)
and samples the integrated volume by the receiver's view depth, the axis the
froxel grid is built on. Neither medium is counted twice, and receivers never
sample cells behind their own surface.

#### 4.2.3 `scene::environment::SkyLight`

`SkyLight` provides environment-family coupling for atmosphere, fog, local
media, and indirect-lighting consumers.

Required authored fields:

- `enabled`
- `source`
- `cubemap_resource`
- `intensity_mul`
- `tint_rgb`
- `diffuse_intensity`
- `specular_intensity`
- `source_cubemap_angle_radians`
- `lower_hemisphere_is_solid_color`
- `lower_hemisphere_blend_alpha`
- `lower_hemisphere_color`
- `volumetric_scattering_intensity`
- `affect_reflections`

Authoring file:

- [SkyLight.h](/F:/projects/DroidNet/projects/Oxygen.Engine/src/Oxygen/Scene/Environment/SkyLight.h)

#### 4.2.4 Per-light atmosphere authority

V0.1 source authority is `DirectionalLight.AtmosphereLightSlot`, using the
existing None/Primary/Secondary enum and setter/getter names. A separate
scene-global `Sun` component/pointer is not introduced. DemoShell controls or
presets may select a light for editing, but that UI selection is not another
stored atmospheric assignment or a synthetic-vs-scene fallback policy.

Primary/Secondary are stable integration assignments, not body type, brightness
priority or promotion rules. An existing `ResolveMoon` convenience alias does
not implement lunar textures, phases or orbital simulation. The exact production
contract is
[the rendering extension](editor-rendering.md#3-independent-directional-array-and-atmosphere-assignments).

#### 4.2.5 `scene::DirectionalLight`

Atmospheric integration retains every positive secondary illuminance component.
Do not apply a fixed source-intensity cutoff before integration: a small
scene-referred contribution may become significant after exposure. Exact-zero
secondary illumination skips the secondary integration. The shared integrator
applies this rule to sky-view, aerial perspective and distant-sky products.

Store one canonical atmosphere assignment per directional light. Existing native
per-pixel transmittance/disk-luminance parameters remain engine-owned values;
they do not become additional editor sliders by appearing in this LLD. Do not
keep independently editable IsSun/EnvironmentContribution state as a competing
assignment authority.

Resolution is explicit:

1. Validate every stored directional assignment, including hidden/off sources.
   Each non-None slot has at most one occupant. Reject conflicts without a
   traversal-order or brightness winner.
2. Resolve effective node visibility through Local/Inherit and separately apply
   `Common().affects_world`. Neither changes stored assignment. A locally Shown
   child can participate under a Hidden parent.
3. Populate active Primary/Secondary only from their explicit eligible
   occupants. An inactive slot is empty; never fill it by fallback or move
   Secondary into Primary. Ordinary role-None directionals remain eligible for
   direct lighting.
4. Feed both atmospheric sources into scattering/disks and the captured-sky IBL
   product. Associate applicable fog shadowing with the correct per-light shadow
   record. Volumetric fog resolves each active atmosphere slot to its canonical
   directional selection, then follows that source's shadow reference and
   cascade family. The pass has one uint directional-shadow enable switch;
   atmosphere state carries no shadow authority or duplicate cascade counts. An
   absent shadow request is fully visible. Shadow allocation and generation
   validity remain owned by lighting/shadow publication.
5. Invalidate resolver and affected products on
   source/role/participation/effective visibility changes. Preserve unclamped
   physical direction and existing below- horizon invariants.

Aerial-perspective consumers sample the atmosphere-owned camera-volume product;
they do not accept a separate sun direction. The LUT producer owns both
atmospheric sources. No synthetic Primary direction or single-sun lookup is
needed by opaque or translucent AP composition.

`AngularSizeRadians` remains the full analytic disk diameter. V0.1 adds no
finite-source GGX or PCSS effect through that field. Migrate useful old explicit
slots/sun intent into this source, diagnose ambiguity and remove implicit
fallback readers. See [captured-sky IBL](captured-sky-ibl.md) for complete
diffuse/specular products and their Stage-13/forward consumption.

Authoring source: `src/Oxygen/Scene/Light/DirectionalLight.h`.

#### 4.2.6 `scene::LocalFogVolume`

Volumetric injection treats local scattering/emissive values as coefficients
already weighted by local extinction. For total extinction
`sigma = sigma_h + sigma_l`, the source function is
`height_source * (sigma_h / sigma) + (local_scattering * lighting + local_emissive) / sigma`.
Integrated RGB is that source function times `1-exp(-sigma*d)`; vacuum returns
zero RGB and unit transmittance. The height weight is formed before multiplying
RGB. This preserves bright sources without a density-times-RGB overflow and
avoids applying local extinction twice. Temporal filtering and P scaling consume
the integrated result.

The runtime instance SRV has a 64-byte stride. Bytes 0–15 hold camera-relative
position and uniform scale as FP32 bits; 16–27 hold the existing packed
rotation; 28–31 hold UNORM8 albedo/phase; 32–47 hold FP32 radial extinction,
height extinction, scaled height falloff and height offset; 48–59 hold FP32
emissive RGB, with 60–63 reserved zero. Both direct composition and volumetric
injection decode this same record. The separate 16-byte culling sphere is
unchanged. Radiometric fields must not narrow to R11G11B10: small transfer
coefficients and bright emission are required before integration. This adds 16
bytes per uploaded instance.

Optically thin media use a series for `1-exp(-x)` and its continuous integral
`(1-exp(-extinction*d))/extinction`, whose zero-extinction limit is `d`.
Atmosphere integration has no positive extinction floor. Signed local-fog height
integrals factor from the denser endpoint, avoiding a growing exponential
multiplied by an underflowing prefactor; the existing height clipping policy is
retained.

Local fog volumes are **node-attached** components, not `SceneEnvironment`
systems.

Required placement:

- `src/Oxygen/Scene/Environment/LocalFogVolume.h`
- `src/Oxygen/Scene/Environment/LocalFogVolume.cpp`

Required traits:

- derives from `Component`
- requires `detail::TransformComponent`

Required authored fields:

- `enabled`
- `radial_fog_extinction`
- `height_fog_extinction`
- `height_fog_falloff`
- `height_fog_offset`
- `fog_phase_g`
- `fog_albedo`
- `fog_emissive`
- `sort_priority`

This component exists on scene nodes because:

- there can be many of them
- they require transforms
- they must be independently sorted and culled

### 4.3 `SceneEnvironment` Rules

`SceneEnvironment` remains the owner of:

- `Sun`
- `SkyAtmosphere`
- `Fog`
- `SkyLight`
- `SkySphere`
- `VolumetricClouds`
- `PostProcessVolume`

It does **not** own `LocalFogVolume` instances.

The environment implementation must preserve:

- scene-global environment systems in `SceneEnvironment`
- local media instances on regular scene nodes

### 4.3.1 `PostProcessVolume` Scope Note

`PostProcessVolume` remains a `SceneEnvironment` system, but it is **out of
scope** for this design except where post-process consumption depends on the new
environment-family products.

This document does not require widening `PostProcessVolume` itself.

## 5. Serialized Data in `src/Oxygen/Data`

### 5.1 Current Data-Layer Status

The scene-asset environment records have already been widened to the v3 shape
needed by the current environment lane:

- `SkyAtmosphereEnvironmentRecord` carries the expanded sky/atmosphere authored
  fields, including Mie absorption, luminance factors, aerial controls,
  height-fog contribution, trace scale, transmittance minimum light elevation,
  holdout, and main-pass visibility.
- `FogEnvironmentRecord` carries height-fog, second-layer, cubemap,
  directional-inscattering, sky-atmosphere coupling, volumetric-fog, and
  visibility fields.
- `SkyLightEnvironmentRecord` carries real-time capture, lower-hemisphere,
  volumetric-scattering, reflection, and global-illumination fields.
- `LocalFogVolumeRecord` exists as a node-attached component record.

These records are not proof that renderer fog parity is complete. They only mean
the data layer no longer blocks the renderer from consuming the required
authored parameters.

Relevant files:

- [PakFormat_world.h](/F:/projects/DroidNet/projects/Oxygen.Engine/src/Oxygen/Data/PakFormat_world.h)
- [SceneAsset.h](/F:/projects/DroidNet/projects/Oxygen.Engine/src/Oxygen/Data/SceneAsset.h)

### 5.1.1 Screen HZB Mandate For Local Fog

The first-wave local-fog renderer path is not allowed to reinterpret missing
screen-HZB plumbing as optional. If Vortex or the Graphics backend does not yet
publish Screen HZB in the UE5.7 shape needed by local fog, the implementation
must add that backend/publication path cleanly before local fog can be
considered complete.

Rules:

- `depth/HZB if available` is not an implementation escape hatch for local fog.
- Stage 5 Screen HZB publication is first-wave work for the environment lane
  whenever local fog depends on it.
- The implementation must mirror UE5.7 screen-HZB semantics rather than
  improvising a reduced substitute or reusing unrelated HZB products.
- The required Screen HZB shape is the UE5.7 default path: mip 0 is
  half-resolution, rounded up to power-of-two extents, and the published mip
  count is derived from that reduced extent rather than from full-resolution
  SceneDepth.

### 5.2 Serialization Contract

#### 5.2.1 Environment Block Versioning

The environment data contract uses the v3 scene-asset shape. The loader
validates environment record sizes with exact `record_size == sizeof(T)` checks,
and the cooker emits records using the current v3 struct sizes.

This design does **not** rely on `>= sizeof(T)` validation or per-record version
tags. If a future compatibility layer is wanted, it must be designed explicitly
as a follow-up, not improvised during fog implementation.

#### 5.2.2 Expanded Environment Records

The v3 environment records must continue to expose:

- `SkyAtmosphereEnvironmentRecord`
- `FogEnvironmentRecord`
- `SkyLightEnvironmentRecord`

Fields must match the authored Scene types in Section 4.

`SkyAtmosphereEnvironmentRecord` must explicitly include:

- `mie_absorption_rgb[3]`
- `sky_luminance_factor_rgb[3]`
- `sky_and_aerial_perspective_luminance_factor_rgb[3]`
- `aerial_scattering_strength`
- `aerial_perspective_start_depth_m`
- `height_fog_contribution`
- `trace_sample_count_scale`
- `transmittance_min_light_elevation_deg`
- holdout / main-pass visibility flags

`FogEnvironmentRecord` must explicitly include:

- second fog layer fields
- fog inscattering luminance
- sky-atmosphere ambient contribution color scale
- inscattering cubemap asset key
- cubemap angle / tint / directional-distance fields
- directional inscattering luminance / exponent / start distance
- `end_distance`
- `fog_cutoff_distance`
- full volumetric-fog fields
- holdout / main-pass / reflection-capture / real-time-sky-capture flags

`SkyLightEnvironmentRecord` must explicitly include:

- `source_cubemap_angle_radians`
- `lower_hemisphere_is_solid_color`
- `lower_hemisphere_blend_alpha`
- `lower_hemisphere_color`
- `volumetric_scattering_intensity`
- `affect_reflections`

#### 5.2.3 Local Fog Volume Record

`LocalFogVolumeRecord` is the component record for node-attached local fog
volumes.

This should be a **component table record**, not an environment-block record,
because local fog volumes are:

- attached to nodes
- spatially local
- multiple per scene

Required data type:

- `pak::world::LocalFogVolumeRecord`
- new `ComponentType::kLocalFogVolume`
  - FourCC: `0x474F464C` // `'LFOG'`

Required loader/parser coverage:

- `src/Oxygen/Core/Meta/Data/ComponentType.inc`
- `src/Oxygen/Data/ComponentType.h`
- `PakFormat_world.h`
- `PakFormatSerioLoaders.h`
- `SceneAsset.h`
- `SceneAsset.cpp`
- `ComponentTraits<>`
- any scene-loader mapping code that instantiates scene-node components

Placement rule:

- `LocalFogVolumeRecord` lives in the **normal component table directory**
  alongside `Renderable`, camera, and light records
- it does **not** live in the trailing environment-system block

#### 5.2.4 Migration Strategy

The chosen strategy remains:

1. v3 scene assets are the valid input shape for the widened environment lane.
2. Target scenes must be cooked as v3 before they can exercise full
   atmosphere/fog parity.
3. No hidden runtime widening/compatibility shim is assumed.
4. Tooling may offer offline migration helpers later, but renderer fog
   implementation must not depend on them.

## 6. DemoShell Authoring and Runtime Surface

This section is mandatory. The design is incomplete unless the authoring/debug
runtime surface is specified.

### 6.1 Owner Files

The DemoShell environment authoring stack is:

- [EnvironmentSettingsService.h](/F:/projects/DroidNet/projects/Oxygen.Engine/Examples/DemoShell/Services/EnvironmentSettingsService.h)
- [EnvironmentSettingsService.cpp](/F:/projects/DroidNet/projects/Oxygen.Engine/Examples/DemoShell/Services/EnvironmentSettingsService.cpp)
- [EnvironmentVm.h](/F:/projects/DroidNet/projects/Oxygen.Engine/Examples/DemoShell/UI/EnvironmentVm.h)
- [EnvironmentVm.cpp](/F:/projects/DroidNet/projects/Oxygen.Engine/Examples/DemoShell/UI/EnvironmentVm.cpp)
- [EnvironmentDebugPanel.h](/F:/projects/DroidNet/projects/Oxygen.Engine/Examples/DemoShell/UI/EnvironmentDebugPanel.h)
- [EnvironmentDebugPanel.cpp](/F:/projects/DroidNet/projects/Oxygen.Engine/Examples/DemoShell/UI/EnvironmentDebugPanel.cpp)

### 6.2 `EnvironmentSettingsService` Responsibilities

`EnvironmentSettingsService` is the runtime orchestration and persistence owner
for the environment panel. It already:

- hydrates scene-authored environment state from `SceneAsset`
- stores UI-side cached environment state
- manages dirty domains
- applies pending changes to the active scene
- owns preset application
- handles synthetic sun fallback
- tracks atmosphere LUT status from the renderer

Hydration ownership note:

- `SceneAsset` is a read-only data view only
- `EnvironmentSettingsService::HydrateEnvironment(...)` is a DemoShell/runtime
  consumer, not a Data-layer API
- scene-global environment records hydrate through:
  - `EnvironmentSettingsService::HydrateEnvironment(...)`
  - the scene-loader environment build step
- node-attached local fog volume records hydrate through the scene-node build
  path, not through `SceneEnvironment`

For the full environment design it must be expanded to manage:

- full atmosphere authored state
- full fog/volumetric-fog authored state
- full sky-light authored state
- two atmosphere-light slots
- local fog volume editing state
- renderer debug state for:
  - atmosphere LUT validity
  - aerial-perspective volume state
  - sky-light capture state
  - local-fog-volume GPU state
  - volumetric-fog history/state

### 6.3 Dirty-Domain Expansion

Current dirty domains are too coarse.

Replace or expand with explicit domains:

- `kAtmosphereModel`
- `kAtmosphereLights`
- `kHeightFog`
- `kLocalFogVolumes`
- `kVolumetricFog`
- `kSkyLight`
- `kSkybox`
- `kSkySphere`
- `kSun`
- `kRendererFlags`
- `kPreset`

Rules:

- sun edits that affect atmosphere-light slot 0 must dirty both `kSun` and
  `kAtmosphereLights`
- atmosphere-light slot edits must dirty atmosphere products that depend on them
- fog edits that affect volumetric-fog integration must dirty both `kHeightFog`
  and `kVolumetricFog` where applicable
- local-fog-volume list edits must dirty:
  - `kLocalFogVolumes`
  - `kVolumetricFog` when injection is enabled
  - `kPreset` if a preset owns the current local fog volume set

### 6.4 `EnvironmentVm` Contract

`EnvironmentVm` must expose explicit getters/setters for all authored fields. It
must stop treating key renderer-owned state as opaque where the user must
control authoring.

Required new VM surfaces:

- atmosphere:
  - transform mode
  - sky luminance factor
  - sky+aerial luminance factor
  - aerial start depth
  - height-fog contribution
  - trace sample count scale
  - transmittance minimum light elevation
  - holdout / main-pass visibility
- atmosphere lights:
  - slot 0/1 enable
  - scene light binding or manual override
  - per-slot direction override
  - per-slot transmittance mode
- fog:
  - second fog layer
  - cubemap inscattering controls
  - directional inscattering controls
  - end distance / cutoff distance
  - full volumetric-fog settings
  - visibility flags
- sky light:
  - real-time capture enable
  - lower hemisphere color
  - volumetric scattering intensity
- local fog volumes:
  - list/add/remove/select
  - selected-volume parameter editing

### 6.5 `EnvironmentDebugPanel` Requirements

The panel must be expanded from a partial environment debug UI into a complete
authoring and diagnostics surface.

Required top-level sections:

1. `Renderer State`
   - LUT generation state
   - aerial-perspective state
   - distant-sky-light / sky-capture state
   - local-fog-volume count / tile-culling status
   - volumetric-fog state / history validity
2. `Atmosphere Lights`
   - slot 0
   - slot 1
   - resolved scene bindings / overrides
3. `Sun`
   - historical panel name for an explicitly selected directional-light editor;
     it must use canonical per-light assignment and cannot create a second
     scene-global Sun authority or implicit promotion
4. `Sky Atmosphere`
   - all atmosphere model parameters
5. `Height Fog`
   - both fog layers
   - cubemap and directional inscattering
   - atmosphere/fog coupling controls
6. `Local Fog Volumes`
   - volume list
   - selected volume editor
   - create/delete controls
   - visualization toggles
7. `Sky Light`
   - source/capture/volumetric scattering controls
8. `Sky Sphere`
   - retained fallback path

### 6.6 Preset Responsibilities

Current presets only cover a reduced atmosphere/fog set. The design now
requires:

- presets to explicitly set both atmosphere-light slots or disable slot 1
- presets to declare whether local fog volumes exist
- presets to define volumetric-fog defaults
- presets to define sky-light capture behavior

If presets do not support some fields initially, the implementation must define
default safe values in the preset loader rather than leaving them undefined.

Required expanded preset schema:

The following historical preset sketch predates canonical per-light assignment.
Its separate `primary_sun` must be consolidated into explicit light definitions;
new presets do not retain duplicate Sun/atmosphere-slot sources. The V0.1
extension controls assignment, including intentionally empty Primary/Secondary.

```cpp
struct EnvironmentPresetDataV2 {
  std::string_view name;

  // Mandatory
  SunPreset primary_sun;
  AtmospherePreset atmosphere;
  HeightFogPreset height_fog;
  SkyLightPreset sky_light;

  // Mandatory renderer/family defaults
  VolumetricFogPreset volumetric_fog;
  AtmosphereLightSlotPreset primary_atmosphere_light;
  AtmosphereLightSlotPreset secondary_atmosphere_light;

  // Optional
  std::vector<LocalFogVolumePreset> local_fog_volumes;
  SkySpherePreset sky_sphere;
  SkyboxPreset skybox;
};
```

Preset container note:

- `std::vector<LocalFogVolumePreset>` is intentional here to keep the design
  simple for variable-sized authored local-fog-volume sets.
- If the implementation wants compile-time constant presets, it may replace that
  field with `std::span<const LocalFogVolumePreset>` backed by static arrays
  without changing the authoring semantics of this design.

Preset rules:

- mandatory groups must always be authored in each preset
- optional groups must either:
  - be fully specified, or
  - explicitly opt into `inherit_current_scene_value`
- presets must never leave slot 1 / volumetric fog / local fog volumes in an
  ambiguous partially-authored state

### 6.7 Persistence Schema

`EnvironmentSettingsService` currently uses a settings schema version key.

For the full environment design, bump the schema version and add persisted keys
for:

- all widened atmosphere fields
- all widened fog fields
- all widened sky-light fields
- atmosphere-light slot configuration
- local fog volume authored list
- renderer-debug convenience toggles where user-controlled

Do **not** silently drop widened fields on save/load.

## 7. Renderer Translation in `src/Oxygen/Vortex`

### 7.1 Input Ownership

`EnvironmentLightingService` consumes:

- scene-global authored environment systems from `SceneEnvironment`
- node-attached `LocalFogVolume` components from the active scene graph
- selected atmosphere-light directional lights from the scene light set
- sky-light authored state
- scene textures and view state

Local-fog discovery mechanism:

- use the existing `Scene::Traverse()` / `SceneTraversal` surface to gather
  `LocalFogVolume` components from the active scene graph
- perform this gather in the per-frame or change-driven environment gather pass
  using deterministic traversal order
- do **not** invent a separate component registry for the first implementation
  unless a later optimization plan explicitly adds one

### 7.2 Translation Stages

#### 7.2.1 Scene -> Stable Environment State

Per scene / change-driven:

1. read `SkyAtmosphere`
2. build canonical atmosphere coefficients and transform state
3. read `Fog`
4. read `SkyLight`
5. resolve atmosphere-light slot bindings from directional lights using the
   rules in Section 4.2.5
6. detect local-fog-volume instances and build a stable authored snapshot

#### 7.2.2 Stable State -> Cached Products

On invalidation:

1. regenerate transmittance LUT
2. regenerate multi-scattering LUT
3. regenerate distant sky-light LUT
4. refresh sky-light processed capture products

#### 7.2.3 View -> Per-View Products

Per view:

1. build sky-view LUT
2. build camera aerial-perspective volume
3. sort and upload local fog volumes
4. prepare volumetric-fog resources and history state

#### 7.2.4 Stage 14/15 Pass Order and Resource Flow

The implementation must follow this order unless a later approved design
revision replaces it.

| Order | Stage     | Pass / Step                                        | Inputs                                                                      | Outputs                                               | Required state transition            |
| ----- | --------- | -------------------------------------------------- | --------------------------------------------------------------------------- | ----------------------------------------------------- | ------------------------------------ |
| 1     | pre-stage | atmosphere-state translation                       | `SkyAtmosphere`, `Fog`, `SkyLight`, atmosphere lights                       | stable family state                                   | CPU only                             |
| 2     | pre-stage | atmosphere LUT invalidation/update                 | stable atmosphere state                                                     | transmittance + multi-scatter + distant skylight LUTs | UAV write -> SRV                     |
| 3     | pre-stage | per-view sky-view LUT build                        | stable atmosphere state, per-view camera                                    | `SkyViewLut`                                          | UAV write -> SRV                     |
| 4     | pre-stage | per-view camera aerial perspective build           | LUTs, atmosphere lights, per-view camera                                    | `CameraAerialPerspectiveVolume`                       | UAV write -> SRV                     |
| 5     | Stage 14  | local fog volume gather/sort/upload                | scene traversal results                                                     | GPU instance + tile inputs                            | upload -> SRV/UAV                    |
| 6     | Stage 14  | local fog tiled culling                            | local fog GPU instance data, SceneDepth, Stage 5 Screen HZB products        | tile buffers/textures + draw-indirect buffers         | UAV write -> SRV/UAV                 |
| 7     | Stage 14  | volumetric fog grid allocate/clear                 | fog model, view data                                                        | empty froxel resources                                | UAV write                            |
| 8     | Stage 14  | volumetric light injection                         | froxel grid, atmosphere lights, local lights, shadows                       | scattering/extinction intermediates                   | UAV write                            |
| 9     | Stage 14  | optional local-fog injection into volumetric fog   | local fog data, froxel grid                                                 | updated volumetric media                              | UAV write                            |
| 10    | Stage 14  | volumetric final integration                       | intermediates                                                               | `IntegratedLightScattering`                           | UAV write -> SRV                     |
| 11    | Stage 15  | sky-atmosphere render                              | SceneColor, SceneDepth, LUTs, atmosphere lights                             | updated SceneColor                                    | RTV + depth-read                     |
| 12    | Stage 15  | height fog composite                               | SceneColor, SceneDepth, fog model, LUT/AP products, optional volumetric SRV | updated SceneColor                                    | RTV + depth-read + SRV               |
| 13    | Stage 15  | local fog volume composite when not injection-only | SceneColor, SceneDepth, tile buffers/textures, local fog data               | updated SceneColor                                    | RTV + depth-read + SRV               |
| 14    | Stage 15  | final environment-family closeout                  | stage outputs                                                               | stable `SceneColor` for later stages                  | RTV -> later stage SRV/RTV as needed |

Junior implementation rule:

- every Stage 14 product consumed by Stage 15 must have an explicit
  write-to-read transition
- do not rely on implicit resource-state promotion between the volumetric and
  composition passes
- do not treat Screen HZB as optional for local fog. If the Vortex/Graphics path
  is missing it, implement it before claiming Stage 14 local-fog culling is
  aligned with UE5.7.

### 7.3 Required Vortex Runtime Types

Add or expand:

- `AtmosphereModel`
- `AtmosphereLightModel[2]`
- `HeightFogModel`
- `SkyLightEnvironmentModel`
- `LocalFogVolumeInstance`
- `VolumetricFogModel`
- `EnvironmentFrameBindings`
- `EnvironmentViewProducts`

### 7.4 Required Vortex Service Internal Subsystems

Split renderer internals into clear owners:

- `AtmosphereState`
- `AtmosphereLightState`
- `AtmosphereLutCache`
- `SkyLightCaptureState`
- `HeightFogState`
- `LocalFogVolumeState`
- `VolumetricFogState`

This prevents the implementation from collapsing everything into one giant
service file.

### 7.5 Shader Design Responsibilities

This document includes shader responsibilities as part of the design; no
separate shader-spec document is required for the first implementation pass.

Required shader file families:

- `AtmosphereTransmittanceLutCS`
  - input: stable atmosphere coefficients
  - output: transmittance LUT
- `AtmosphereMultiScatteringLutCS`
  - input: atmosphere coefficients + transmittance LUT
  - output: multi-scattering LUT
- `AtmosphereSkyViewLutCS`
  - input: atmosphere coefficients + atmosphere lights + LUTs
  - output: sky-view LUT
- `AtmosphereCameraAerialPerspectiveCS`
  - input: atmosphere coefficients + atmosphere lights + LUTs + per-view camera
  - output: camera aerial-perspective volume
- `DistantSkyLightLutCS`
  - input: atmosphere coefficients + atmosphere lights + LUTs
  - output: distant sky-light LUT
- `SkyAtmospherePS`
  - input: sky-view LUT / atmosphere lights / holdout flags
  - output: sky-atmosphere scene contribution
- `HeightFogCommon`
  - input: dual fog layers, cubemap inscattering, atmosphere contribution,
    optional volumetric fog SRV
  - output: fog color + transmittance
- `LocalFogVolumeCommon`
  - input: local fog instance data, directional light, sky light, `PhaseG`
  - output: local medium color + coverage
- `LocalFogVolumeTiledCullingCS`
  - input: local fog instances + per-tile frustum planes + Screen HZB bindings
  - classification: cull against tile frustum planes before the HZB visibility
    test; do not fall back to screen-rect overlap as the primary tile test
  - output: tile lists / draw-indirect buffers
- `LocalFogVolumeSplatPS` / `LocalFogVolumeComposePS`
  - input: SceneColor, SceneDepth, local fog tile/instance data
  - output: local fog composite into SceneColor
  - parity target: UE5.7's dedicated local-fog splat/composition path; the
    current Vortex compose naming is acceptable only if the shader behavior and
    pass shape match the UE contract
- `VolumetricFogInjectCS`
  - input: froxel grid + lights + shadows
  - output: scattering/extinction intermediates
- `VolumetricFogFinalIntegrationCS`
  - input: volumetric intermediates
  - output: `IntegratedLightScattering`

Shader design rule:

- the junior implementation must mirror the ownership split in C++: atmosphere
  LUT generation, height fog, local fog, and volumetric fog are separate shader
  families, not one catch-all environment shader blob
- local fog tiled culling must consume the full UE5.7-shaped Screen HZB
  contract, including active view-rect mapping; it must not assume the HZB
  covers the full scene-texture extent for sub-viewport views

## 8. Continuation Order and File Ownership

This is the order for continuing the environment lane. Existing authoring, data,
and DemoShell surfaces should be verified and preserved, not duplicated or
replaced by parallel legacy paths.

### 8.1 Authoring Layer First

1. verify and preserve Scene auth types:
   - `SkyAtmosphere`
   - `Fog`
   - `SkyLight`
   - `DirectionalLight`
2. verify and preserve node component:
   - `LocalFogVolume`
3. keep Scene docs aligned:
   - `src/Oxygen/Scene/Environment/README.md`

### 8.2 Serialization Layer Second

1. preserve v3 `PakFormat_world.h` environment records
2. preserve `LocalFogVolumeRecord`
3. keep loaders and `SceneAsset` exact-size validation aligned with v3
4. keep scene-loader hydration aligned with the authored surfaces

### 8.3 DemoShell Layer Third

1. keep `EnvironmentSettingsService` aligned with the full authored surface
2. keep `EnvironmentVm` aligned with the full authored surface
3. keep `EnvironmentDebugPanel` aligned with the full authored surface
4. preserve the widened persistence schema
5. keep presets explicit for atmosphere lights, fog modes, local fog, and
   sky-light capture defaults

### 8.4 Renderer Layer Fourth

1. preserve stable environment-state translation
2. preserve atmosphere-light slot translation
3. preserve the atmosphere LUT pipeline
4. preserve sky-atmosphere rendering
5. preserve camera aerial perspective
6. verify Stage 5 Screen HZB publication for environment consumers
   - this includes the active view-rect mapping surface and sub-viewport-safe
     Stage 14 local-fog consumption, not only raw HZB extents
7. implement full height fog
8. implement local fog volumes
9. implement volumetric fog
10. implement sky-light coupling
11. implement full publication bindings

Implementation note:

- Local fog must not resume on a placeholder Stage 5. If Screen HZB is missing
  in Vortex, this renderer-layer sequence must fill that gap before local-fog
  culling/proof is treated as production-credible.

### 8.5 Proof and Validation Last

1. source-level tests
2. scene-hydration tests
3. DemoShell environment service/panel tests
4. VortexBasic runtime validation tests
5. Async runtime validation tests

## 9. Validation Requirements

### 9.1 Scene Layer

Maintain or add tests for:

- widened `SkyAtmosphere`
- widened `Fog`
- widened `SkyLight`
- `DirectionalLight` atmosphere-light slot behavior
- `LocalFogVolume`

### 9.2 Data Layer

Maintain or add tests for:

- widened environment record round-tripping
- `LocalFogVolumeRecord` parsing
- scene asset compatibility / version migration behavior

### 9.3 DemoShell Layer

Maintain or add tests for:

- `EnvironmentSettingsService` hydration and apply
- dirty-domain behavior
- atmosphere-light slot resolution
- local fog volume list editing
- preset correctness
- persistence schema migration

### 9.4 Renderer Layer

Add tests and runtime proof for:

- atmosphere LUT invalidation/versioning
- dual atmosphere-light data flow
- camera aerial perspective
- height-fog + sky-atmosphere coupling
- local fog volume sorting/HZB culling/shading
- volumetric fog integration
- sky-light coupling

### 9.5 Validation Proof

Validation must compare against reference artifacts, not only Vortex
self-baselines.

Required proof surfaces:

- VortexBasic controlled environment scene
- Async migrated runtime scene
- Reference captures / measurements for:
  - sky atmosphere
  - height fog
  - local fog volumes
  - volumetric fog
  - sky-light contribution

## 10. Deferred items

The current environment path implements atmosphere, two atmosphere-light slots,
analytic height/local fog, volumetric fog, publication and DemoShell authoring.
Captured atmosphere/height-fog and specified-cubemap diffuse/specular products
use automatic immediate/budgeted updates through
[VX-IBL-01](../../plan/vortex/VX-IBL-01/README.md). Stage 13 and forward
surfaces consume the complete product set. Remaining extensions have shared
tracker entries:

- VX-FOG-01: height-fog inscattering cubemaps.
- VX-AP-01: reflection/360-view aerial-perspective resources.
- VX-SKY-01: cubemap blending, occlusion/baking and probe extensions.
- VX-FAMILY-01: volumetric clouds and heterogeneous volumes.

See [OPEN_ITEMS.md](../../plan/vortex/OPEN_ITEMS.md) for status and next
actions.

## 11. Implemented coverage and remaining extensions

Height fog uses the analytic two-layer path. Local fog has per-view packing,
tiled HZB culling, analytic composition and volumetric injection. Volumetric fog
publishes integrated scattering with history/reprojection; the environment
service publishes the corresponding frame/view bindings. These paths are
implemented in `EnvironmentLightingService.cpp`, `Fog.hlsl`, the local-fog
passes and `VolumetricFog.hlsl`.

The recorded runtime, shader and publication checks belong to
[height fog](../../plan/vortex/VTX-M04D.2/validation.md),
[local fog](../../plan/vortex/VTX-M04D.3/validation.md),
[volumetric fog](../../plan/vortex/VTX-M04D.4/validation.md) and
[aerial perspective](../../plan/vortex/VTX-M04D.6/validation.md).

Remaining work is tracked in [OPEN_ITEMS.md](../../plan/vortex/OPEN_ITEMS.md):
height-fog cubemap sampling (VX-FOG-01), reflection-view AP resources
(VX-AP-01), clouds and heterogeneous volumes (VX-FAMILY-01). The authored
height-fog cubemap currently publishes an invalid SRV and zero mip count; the
reflection-360 AP constant remains zero.
