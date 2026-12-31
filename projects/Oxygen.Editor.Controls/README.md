# Oxygen.Editor.Controls

The editor's shared WinUI control library: property rows, the sections that hold
them and the field editors every editor module composes, with one look owned
here. Namespace `Oxygen.Editor.Controls`.

## Controls

| Control              | Role                                                                                    |
| -------------------- | --------------------------------------------------------------------------------------- |
| `PropertyCard`       | One property row: label, editor, qualifier, override bar and reset; inline or stacked.  |
| `PropertiesExpander` | A collapsible section of rows with a header, icon, description and header actions.      |
| `NumberField`        | A row around a NumberBox: unit, prefix, mixed value, validation and applicability text. |
| `ToggleField`        | A row around a ToggleSwitch; a `null` value shows mixed.                                |
| `ColorField`         | A row around a linear ColorBox; `ColorFieldKind` decides range, picker and qualifier.   |
| `SourceModeField`    | A row of `Segmented` modes with a caption line and an optional source button.           |
| `DiagnosticCard`     | A finding: message, a preview of the items it is about, expandable to all; no icon.     |
| `IssueRow`           | One issue of a list, as a card that opens: severity, sentence, where, actions, details. |
| `IssueItem`          | One item in the details of an `IssueRow`: what, where, its actions, and a menu.         |
| `SeverityIcon`       | The icon of a `FindingSeverity`, by shape and colour, at the size of its font.          |
| `SeverityFilter`     | A quiet toggle that shows or hides the findings of one severity in a list.              |
| `LodPolicyEditor`    | A geometry's LOD policy: its kind, then its boundaries under a quiet disclosure.        |

A `PropertiesExpander` with a `SectionName` opens as the user left it.
`OpenSections` keeps what they open and close on the header of a section; what
the code opens is not kept. The panel around the sections says where they are
kept:

```xml
<Grid editorcontrols:PropertiesExpander.KeptIn="{x:Bind ViewModel.OpenSections, Mode=OneWay}">
```

`OverrideState`, `OverrideStates` and `PropertyLayout` are the rows' shared
types. The fields never edit a model: they expose values and forward their
editors' events with themselves as sender, so a field's `Tag` names it. A
`NumberField` whose property a schema describes takes its unit from it, as
`PropertyUnit`; `Unit` is for a value that no schema describes. A row with a
`Description` tells it in its tooltip and as help text for a screen reader,
never beside the label: the row keeps its height and its layout.
`DiagnosticCard` shows its `FindingSeverity` with its background and `IssueRow`
with its icon. A card's items show in place, never only in a tooltip.

`IssueRow` knows nothing of what its issue is about. Its owner gives it an
element or data as `Actions` and `Details`, with a template selector when rows
of several kinds share a list, and handles them. A busy row shows its `Progress`
in their place. A click anywhere on the header opens the card. Its details are
`IssueItem`s, which share the header's columns: words, actions, arrow. Every
button of a list has one width there, so its owner sets none. The Problems panel
and the Cooking panel's issues use it.

`LodPolicyEditor` composes the fields for one value, a `LodPolicy`, over its
`LodPolicyEditorModel`. The model holds the rows (the kind, the fixed LOD, the
distance or screen-space error boundaries fitted to the LOD count) and hands
each whole policy, or `null` on reset, to its owner's write. The owner decides
what the policy overrides and shows it with `LodPolicyEditorState`: the Scene
Inspector a node's override of its asset, the Model Editor a model's import
default. `LodPolicyShapes` creates and fits the policies.

## Styles

The fields are templated controls; `LodPolicyEditor` is a user control that
composes them. Their default styles live in `src/PropertyEditors/`, one
dictionary per control, and `src/Themes/Generic.xaml` merges them. Each control
dictionary merges the shared resources it uses (the brushes and metrics of
`src/Themes/ThemeResources.xaml`, the value box looks of
`src/PropertyEditors/PropertyValueBoxes.xaml`), so it resolves them wherever it
is merged. The framework loads `Generic.xaml` for the controls'
`DefaultStyleKey`; consumers never merge it, and never redefine its resource
keys.

Consumers merge only `src/Themes/EditorStyles.xaml`, into
`Application.Resources` after `XamlControlsResources`, for the keyed styles of
their own elements:

```xml
<ResourceDictionary Source="ms-appx:///Oxygen.Editor.Controls/Themes/EditorStyles.xaml" />
```

| Key                             | For                                                     |
| ------------------------------- | ------------------------------------------------------- |
| `PropertyNumberBoxStyle`        | A standalone `DroidNet.Controls.NumberBox` in a row.    |
| `PropertyVectorBoxStyle`        | A standalone `DroidNet.Controls.VectorBox` in a row.    |
| `QuietActionButtonStyle`        | A borderless icon button, such as add, remove or reset. |
| `UnitSuffixTextStyle`           | A unit after a value.                                   |
| `RightAlignedToggleSwitchStyle` | A switch at the end of a settings row.                  |
| `QuietDisclosure`               | An `Expander` whose header is a borderless chevron row. |

## Tests

`tests/Unit.UI` hosts the controls in the shared WinUI test host. `testing/` is
the test kit (`PropertyEditorProbes`) other modules' UI tests use to find and
drive the controls' template parts.
