# Virtual paths

- **Purpose:** How an asset is named, and which names are refused.
- **Status:** Built.
- **Reviewed:** 2026-12-23

A virtual path identifies an asset: `/<mount>/<segment>/.../<leaf>`, in UTF-8.
`AssetKey::FromVirtualPath` hashes its bytes, so the path is the identity. The
rules below are implemented by
[VirtualPath.h](../../src/Oxygen/Content/VirtualPath.h) and, with the same
refusal codes, by the editor's `Oxygen.Managed.Core`.
[VirtualPathCases.json](../../src/Oxygen/Content/VirtualPathCases.json) states
every rule with accepted and refused inputs; both implementations run it in
their tests, so what the cooker accepts, the editor accepts.

## Why these rules

The pak identifies assets by key only; paths appear in string tables (the loose
index and the pak browse index) with `uint32` offsets. Nothing in a format
limits the length of a path, the number of segments or their characters. The
limits come from the loose cooked tree, where every segment becomes a file or
folder name: a segment must be a valid file name on every platform that holds a
cooked tree, Windows included.

## Segment

Checks run in this order, each over the whole segment; the first that fails
gives the refusal code.

| Order | Rule                                                                                                                       | Code                                  |
| ----- | -------------------------------------------------------------------------------------------------------------------------- | ------------------------------------- |
| 1     | Not empty                                                                                                                  | `vpath.segment.empty`                 |
| 1     | Not `.` or `..`                                                                                                            | `vpath.segment.dot`                   |
| 2     | Valid UTF-8                                                                                                                | `vpath.segment.invalid_utf8`          |
| 3     | No control character (U+0000-U+001F, U+007F-U+009F)                                                                        | `vpath.segment.control_character`     |
| 4     | None of `\ / : * ? " < > \|`                                                                                               | `vpath.segment.reserved_character`    |
| 5     | Every code point assigned in Unicode 15.1                                                                                  | `vpath.segment.unassigned_code_point` |
| 6     | In NFC                                                                                                                     | `vpath.segment.not_nfc`               |
| 7     | No leading or trailing space                                                                                               | `vpath.segment.edge_space`            |
| 7     | No trailing dot                                                                                                            | `vpath.segment.trailing_dot`          |
| 8     | Not a Windows device name: `CON`, `PRN`, `AUX`, `NUL`, `COM1`-`COM9`, `LPT1`-`LPT9`, any ASCII case, alone or before a dot | `vpath.segment.device_name`           |
| 9     | At most 255 bytes, the portable file name bound (ext4 and APFS count bytes, NTFS 255 UTF-16 units)                         | `vpath.segment.too_long`              |

Any segment may contain dots: `Level.v2.oscene`, a folder `v1.2` and a container
segment `Player.input` are valid.

Every import schema that names an asset, or a part of one, references one
definition of this rule:
[`oxygen.name.schema.json`](../../src/Oxygen/Cooker/Import/Schemas/oxygen.name.schema.json).
A pattern cannot express rules 2, 5, 6 and 9, nor the U+0080-U+009F controls of
rule 3, so the cooker checks the asset's virtual path after the schema and
reports the code above. The controls are left out because a pattern means
different characters to the engine's byte-wise validator and to the editor's
UTF-16 one.

The name, mount and reference schemas follow the case table: the cooker's schema
tests run every row of it through them, and a row the rules refuse but a schema
cannot says so with `"schema_accepts": true`. A schema that refuses less than
its row says, or more than the rules do, fails the test.

## Mount

The first segment names the mount: an identifier, `[A-Za-z_][A-Za-z0-9_-]*`
(`vpath.mount.invalid`), at most 255 bytes (`vpath.segment.too_long`). The same
rule names the mounts of a mount table and of a pak catalog. A mount name never
starts with `.`, so a path such as `/.Hidden/Brick.png` names nothing any mount
could serve and is refused where it is written.

The keys of objects created in code, such as input actions and contexts, hash
`/.code/<owner>/<path>` (`AssetKey::FromCodePath`): the owner is `Editor`,
`Examples`, `Scripting` or `Test`, and the leaf has the asset type's extension.
That text is not a virtual path, so no content can take one of these keys.

## Path

Checks run in this order:

1. not empty (`vpath.empty`), starts with `/` (`vpath.not_absolute`), no
   trailing `/` (`vpath.trailing_slash`), no empty segment
   (`vpath.segment.empty`);
2. the mount rule on the first segment;
3. at least one segment after the mount (`vpath.mount_only`);
4. for each further segment in order: the segment rule, the derived content rule
   for an authored path, and, for the leaf, an extension: a dot after its first
   character (`vpath.leaf.missing_extension`).

The leaf's last extension is the asset type; every other dot belongs to the
name.

## References

An authored file names another asset or file by a reference. A reference is one
of two texts:

| Form     | Text                                                                             | Example                                |
| -------- | -------------------------------------------------------------------------------- | -------------------------------------- |
| Absolute | A virtual path in another mount                                                  | `/Engine/Materials/Default.omat`       |
| Relative | Zero or more `..` segments, or a single `.`, then one or more canonical segments | `Brick.otex`, `../Textures/Brick.otex` |

Segments are plain text in NFC, with no percent-encoding: `Brick%20Wall.otex`
names a file of that name, and an `asset:///` URI is refused.

`ResolveReference(anchor, text, rules)` reads a reference in the file whose
identity is `anchor`. Relative text resolves against the folder that holds the
anchor: `../Textures/Brick.otex` in `/Content/Materials/Wall.omat` is
`/Content/Textures/Brick.otex`. Checks run in this order:

1. the anchor is a virtual path;
2. absolute text is a path under `rules`, in another mount than the anchor's
   (`vpath.reference_self_absolute`);
3. relative text is not empty (`vpath.empty`), has no trailing `/`
   (`vpath.trailing_slash`) and no empty segment (`vpath.segment.empty`);
4. after the leading `.` or `..` segments, at least one segment, each passing
   the segment rule, so a later `.` or `..` is refused (`vpath.segment.dot`);
5. the `..` segments stay within the anchor's mount
   (`vpath.reference_outside_mount`);
6. the resolved path passes the path rules under `rules`.

An asset reference is checked as an authored path. A file reference, such as a
texture's image, is checked as a cooked path, so it may name derived content
such as `SourceMedia`.

`RelativeReference(anchor, target)` gives the text a writer stores: the shortest
relative text when both are in one mount, and the target's virtual path
otherwise. It never starts with `./`, and resolving it gives the target back.

## Derived content

A path being authored adds one rule: below the mount, a segment that starts with
`.` (such as `.build` or `.pipeline`) or is `SourceMedia` names derived content
and is refused (`vpath.segment.derived_content`). The identity a manifest job
cooks is such a path, so nothing is cooked into derived content. A path the
engine writes or resolves accepts it.

## Case

Identity is case-sensitive. Two paths equal under Unicode 15.1 simple case
folding (`FoldCase`) are case-only siblings: a case-insensitive file system
holds them in one file, so one is refused where it is authored and the cooker
treats the second as a collision.

## Unicode data

Unicode 15.1 is pinned. Its stability policies guarantee that NFC and simple
case folding of assigned code points never change, so implementations on any
later Unicode version agree on every accepted segment. The engine normalizes
with utf8proc 2.9.0 (Unicode 15.1). Every implementation generates its assigned
ranges and simple case folding table from the one database in
[Unicode](../../src/Oxygen/Content/Unicode/README.md); the Content build turns
it into `Internal/Generated.UnicodeTables.h` through
[UnicodeCodeGen](../../src/Oxygen/Content/Tools/UnicodeCodeGen/README.md).
