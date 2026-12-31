# Property editing

- **Purpose:** How a value is typed, dragged and committed in the inspector, and
  how its rows are laid out and found.
- **Reviewed:** Not yet

## Transform Input

- A number or arithmetic expression such as `90/2` assigns one absolute value to
  every selected target.
- `+=2` and `-=2` apply an offset to each target's value captured when text
  editing began. `*2`, `/2`, `*=2` and `/=2` multiply or divide each target's
  captured value.
- Relative text remains a draft until commit. Enter commits the selected targets
  as one Transform history entry; Escape changes neither the scene nor history.
- The edit is all-or-nothing. Non-finite results, division by zero, and values
  rejected by any selected target's Transform validation are not applied.

## Ownership

`NumberBox` parses arithmetic and carries the raw text through validation and
commit events so `TransformViewModel` can distinguish relative operations. The
Transform view model reads and writes values through the canonical Transform
descriptors and submits target-specific edits through
`EditPropertiesForTargetsAsync`; the scene command service owns validation,
synchronization, dirty state and history.

## Numeric Control Presentation

- Labels are optional. An empty label or `LabelPosition=None` consumes no label
  space.
- Compact left labels sit inside the field border; the label uses its measured
  content width and the value editor fills the remaining width.
- Horizontal scrubbing starts on a visible label, never on the value region.
  Clicking the value enters text editing.
- A pointer press outside the NumberBox ends text editing even when the target
  cannot take focus. Valid drafts commit; invalid drafts cancel.
- Wheel input is left to the containing scroll view. Vector labels may override
  text (`X/Y/Z` or `R/G/B`) and foreground brushes independently.

## Responsive Property Rows

`Oxygen.Editor.Controls.PropertyCard` owns `Layout=Auto/Inline/Stacked`. Auto
measures the available card width, not the window: a shared 124-DIP
`LabelWidth`, a 12-DIP gap, and `EditorMinimumWidth` (128 for scalars, 248 for
XYZ), plus the measured prefix, qualifier and leading accessory footprint.
System text scaling and larger measured editors increase the required width.
Labels wrap rather than losing essential words to ellipsis.

Scalar Inspector cards opt into `PropertyCard.UseEditorLabel`: the owning card
projects its caption, layout policy and annotations onto a single native
NumberBox, including a NumberBox followed by diagnostics. NumberBox owns the
actual drag label and responsive value region; no duplicate static caption or
forwarded pointer handler is used. Replacing content or disabling composition
restores the editor's original local values and bindings. Vector and multi-input
compositions retain their own labels and the card header.

`Qualifier`, `Prefix`, and `LeadingContent` are shared presenters, not numeric
text. Scalar qualifiers stay beside the input in both layouts. Compound
qualifiers follow the complete inline vector or move to the right of the stacked
header. RGB colors and dimensionless RGB multipliers explicitly use Stacked;
colors supply a swatch through LeadingContent, multipliers do not. An empty
prefix, accessory or qualifier consumes no column gap.

Inspector vectors opt into `VectorBox.AutoStackComponents`. When full-width
channels still cannot preserve their usable widths, they become vertical without
replacing editors, changing channel order, or ending transactions. The color
swatch remains at the top of the value region. Each channel's automation name
identifies its property, channel and shared annotation.

`PropertiesExpander.HeaderActions` hosts independent reset actions before the
native disclosure. The native header, icon, wrapping description, expansion
state and keyboard semantics remain intact. Shared Inspector styles use the
standard control templates; view-local NumberBox, VectorBox and PropertyCard
templates are not needed. Numeric fields target a 32-DIP compact height using
minimum heights and padding, so enlarged text can grow them.

A section with a `SectionName` opens as the user left it, in every project:
`OpenSections` keeps what they open and close on its header. What the code
opens, such as for a search or to show a field, is not kept. A panel says where
its sections are kept with the attached property `PropertiesExpander.KeptIn`.

Nested disclosure headers stay neutral when expanded. Chevron direction conveys
expansion; hover and pressed feedback remain subtle, and keyboard focus retains
the native focus visual. Checked-state resources are scoped to disclosure
headers, not selection toggles elsewhere in the Inspector.

## Cursor Feedback

Keep the horizontal scrub cursor change tied to a pressed/active drag, not hover
alone. Microsoft recommends visual hover feedback instead of using a cursor as
hover feedback; use a label hover treatment to teach the scrub affordance. The
drag handle is the visible label, so `SizeWestEast` is shown once the drag
begins.

Native labels emphasize their existing foreground through opacity only, from
0.85 normally to 1 during hover or drag. Font weight, size and geometry remain
unchanged, and compact channel labels retain their RGB/axis brushes.

## Background Color

The Background card uses a Color / Linear RGB header above one compact row: a
display-converted swatch and three equally sized, bordered numeric fields with
colored R/G/B labels. Numeric values remain linear; the swatch picker converts
between display sRGB and linear authoring values. Reset restores the scene
model's default black background through the normal scene command path as one
undoable edit, without changing atmosphere or post-processing.

Directional-light color and Ground Albedo use the same sRGB picker conversion
and linear numeric channels. Display conversion never rewrites an existing
authored color; only a picker edit submits a converted value through the
existing transaction coordinator. RGB multipliers remain unconverted numeric
values.

## Model and View Boundary

Environment and Directional Light property models expose linear `Vector3` colors
and accept linear authoring edits. Views convert picker sRGB values before
submitting edits and create display colors and swatch brushes through
`InspectorRgbPresentation`. Exposure-curve preview points are projected from
authored keys by the view's `InspectorCurvePresentation`, not the model.

Shared field diagnostics expose `HasError`; views convert that boolean to
visibility with the standard converter. Models do not construct UI objects to
report validation errors.

Environment browsing uses explicit `EnvironmentFieldCatalog` metadata and a
view-owned `InspectorSearchModel`. Stable presentation keys distinguish the
scene cards from their canonical authored `PropertyId`s. Matching, applicability
and temporary expansion restoration are headless presentation policy; XAML
declares the sections, disclosures and applicability notes. The view binds
registered fields and retains focus/BringIntoView adapters; it neither searches
realized control text nor wraps card content at runtime. Applicability notes
remain separate from command diagnostics. Section views register their own
controls with `InspectorSceneFieldRegistry`; the host composes views rather than
accessing child namescopes to construct layout. Aerial Start realization,
scrolling and focus live in the Sky section, with acknowledgement only after
focus succeeds.

`SceneSettingsViewModel` owns scene identity and its stable section models:
Backdrop, Sky Light, Sky Atmosphere, Fog, Exposure, Post Processing, Atmosphere
Lights, Scene References and Play. The environment sections borrow one
`SceneEnvironmentEditOwner` and its canonical diagnostics/coordinator.
Atmosphere Lights owns source-role observation, initial reset snapshots, the
role-assignment coordinator and the two canonical Light models. Exposure owns
the scheduled texture feed and curve editor. Child views receive these instances
and never create or dispose replacement models.

Perspective Camera, Environment, Directional Light and atmosphere-source scalar
fields use shared `InspectorNumberField` to compose the existing
PropertyCard/NumberBox diagnostic panel. Its property card directly recognizes
the NumberBox's native caption, and the consumer supplies its existing scoped
card/numeric styles. The control forwards the original edit and validation event
arguments; the owning models and edit coordinators still protect targets,
validate related values and submit commands. Aerial Start retains its
specialized validation/focus composition.

WorldEditor's `InspectorRgbField` shares color and multiplier composition.
Colors use the existing display conversion and captured-owner gesture helper;
multipliers never expose a color picker.
`ExposureCompensationCurveEditorViewModel` owns stable key rows,
finite/increasing-EV validation and add/remove policy while borrowing the
Exposure section's shared scene command, gesture and diagnostic owner. Its view
receives the parent-owned instance and creates the preview points. Every
asset-assigning flyout (geometry, surfaces, cubemaps, the metering mask, scene
references, script slots, script asset parameters and material texture channels)
uses the shared `AssetPicker` of
[`Oxygen.Editor.Pickers`](../../../Oxygen.Editor.Pickers/README.md), which
groups choices as Engine, Packages and Content; each owner's model decides what
the property accepts, keeps the assigned value and captures assignment targets.

Camera binds directly to typed `PropertyBinding<float>` state instead of
duplicate observable value/mixed fields. Disposable
`InspectorBindingRegistration<T>` routes requests, guards model-refresh echoes
and detaches subscriptions. Light's scalar adapters read their binding state
directly; degree/radian and integer-count conversions remain explicit, as do
per-target color/multiplier channel edits. `DirectionalLightShadowsView` uses
the same Light model, and `DirectionalLightOrientation` owns pure Z-up /
emitted-forward -Y conversion.

`TransformEditController` owns captured targets, relative expressions,
wheel-idle work, edit serialization, pending completion and terminal disposal.
Transform's model retains field values, mixed states and source diagnostics. The
host uses `InspectorEditorFactory` with its existing scoped dependencies and
preserves cached editor instances; `InspectorSelectionObserver` owns
component/surface subscriptions and suppresses queued callbacks from old
selections.

Shared Editor.Controls is the sole PropertyCard/PropertiesExpander authority.
WorldEditor's Generic resources reference that owner; the unused local controls,
templates and theme dictionary are retired.

Exposure asset notifications use an injected reactive `IScheduler`. Inspector
composition supplies the existing hosting dispatcher scheduler; standalone
models use immediate delivery without acquiring a WinUI dispatcher. Disposing
the model cancels queued asset notifications and removes the feed subscription.

## Finding and Reading Properties

- **Search** matches labels, original identifiers, descriptions and keywords.
  All the words must match. It opens the sections that match, and shows a value
  that does not apply now, with the reason. Clearing it restores what was open
  before.
- **Messages** stand under the field, are announced politely, and never repeat
  the label. Disabled, None and missing look different. Inspect and Clear are
  separate actions.
- **One scroller.** The component list has a limited height, and the properties
  scroll in what remains of the panel. Nothing inside them scrolls vertically.
- **Disclosures** are quiet: the header spans the width, the chevron is at its
  end, and a static heading does not react. The directions of the Primary and
  Secondary lights start closed.
- Hover and drag never change the size of the text or the shape of a row.

## Choosing the WinUI Mechanism

| Mechanism                     | Use it for                                                                  | Pitfall to avoid                                                                                                              |
| ----------------------------- | --------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------- |
| `UserControl`                 | A cohesive feature section or composed field with a known layout.           | Wrapping every label individually, or embedding another section card inside a card.                                           |
| `Control` / `ControlTemplate` | Existing reusable, themeable controls such as PropertyCard.                 | Copying their large templates into each feature view.                                                                         |
| Dependency property (DP)      | A control input that consumers must bind, style or update.                  | A plain CLR property does not participate in the XAML property system. DP defaults must not share mutable per-instance state. |
| `x:Bind`                      | Typed access to the view's ViewModel or a template's `x:DataType`.          | It defaults to OneTime and uses the view/template object, not automatically DataContext. Specify OneWay/TwoWay intentionally. |
| `{Binding}`                   | DataContext-based content, including template-parent bindings.              | Assuming WinUI supports WPF's FindAncestor binding; use explicit inputs/source or the existing view contract.                 |
| `Style` / resources           | Fonts, padding, alignment, minimum sizes and existing control defaults.     | Styles cannot encapsulate a repeated editor plus diagnostics composition by themselves.                                       |
| `ThemeResource`               | Brushes and other values that must follow theme changes.                    | Hardcoded dark-theme colors or globally overriding unrelated windows.                                                         |
| `Expander`                    | Native disclosure state/input with the existing quiet style.                | Clickable grids, custom pointer toggling, lost focus visuals or a second card border.                                         |
| `DataTemplate`                | Repeated asset/curve rows; declare `x:DataType` when the row type is known. | Using templates as arbitrary file includes for unique feature sections.                                                       |
| `ItemsRepeater`               | Existing repeated content with its existing realization lifecycle.          | Assuming it supplies ListView selection/keyboard behavior or automatic virtualization in an unbounded layout.                 |

Use DIPs, not physical pixels. DPI/rasterization scaling and accessible text
scaling are different inputs and must be checked separately. Use Auto rows,
MinHeight and padding for wrapping content; do not fix row heights or apply
ScaleTransform to simulate compactness. Preserve existing control instances
during reflow so a drag does not lose capture. Keep presentation objects such as
brushes and curve points in the view layer, not the view model.

Keep small code-behind adapters for control-specific edit events, focus,
scrolling, flyout dismissal and realization. Use Toolkit commands for semantic
operations (reset, inspect, clear, add/remove). Do not convert every event into
a command or introduce a behavior package merely to achieve zero code-behind.

## Verification

Focused Debug/x64 verification passes 117 Inspector UI cases, 75 InPlaceEdit
control/parser cases, and 40 native component-field cases covering editing,
undo/redo, Save/reopen and engine synchronization. The runnable editor builds
with MSBuild. Native captures were reviewed for compact Background layouts,
inline XYZ, enlarged-text stacked channels, and neutral expanded disclosure
headers in Light and Dark themes.

Headless verification passes 90 color/history, scheduling, diagnostics and
scene-command cases without initializing WinUI, including all six
`ColorHistoryTests` cases. Native Inspector coverage includes real Background,
Ground Albedo and Directional Light picker events, plus exposure-curve updates
and undo. Native pointer coverage exercises scalar caption dragging, one-step
history, undo/redo and Escape cancellation for Camera, Directional Light and
Environment; shared scalar rows retain the same drag label through responsive
reflow and can drag again after unloading/reloading. Light/Dark disclosures
repeatedly expand and collapse with the correct glyph. Hover/pressed regressions
verify unchanged font metrics and geometry for external and compact labels at
enlarged text sizes. Complete workspace visual acceptance and a native
Comfortable-density selector are outside this focused evidence.
