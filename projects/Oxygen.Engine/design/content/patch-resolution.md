<!--
Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
copy at https://opensource.org/licenses/BSD-3-Clause.
SPDX-License-Identifier: BSD-3-Clause
-->

# Patch resolution

- **Purpose:** Which mounted source wins for a key or a path, and what a mount
  must satisfy.
- **Status:** Built.
- **Reviewed:** 2026-12-23

Read [precedence](#precedence-policy), [path lookup](#virtualpath-resolution)
and [patch admission](#compatibility-validation).

## Precedence Policy

- Resolution policy is fixed to `last-mounted wins`.
- Mount traversal order is highest-precedence to lowest-precedence.
- A mount-level tombstone is terminal:
  - if a mount tombstones a key, lookup returns `not found` immediately;
  - lower-priority mounts are not consulted.
- Only paks carry tombstones, the deletion records of their catalog; a loose
  cooked root deletes nothing.

## AssetKey Resolution

Every key lookup, of an asset, a texture named by key or a physics payload, must
use the shared `PatchResolutionPolicy` rule (`ResolveByPrecedence`):

1. Traverse mounted sources from highest precedence to lowest.
2. For each source:
   - if the source tombstones the key, return `not found` (terminal);
   - else if the source contains the key, return `found(source_id)`;
   - else continue.
3. If no source returns a terminal result, return `not found`.

## VirtualPath Resolution

Virtual-path lookup must route through the same policy surface:

1. Resolve the virtual path in precedence order to a candidate key.
2. Re-run the shared asset-key resolution policy for that candidate key.
3. Return the final `found/not-found` result from step 2.

This guarantees parity between virtual-path and direct asset-key lookups.

## Compatibility Validation

`AddPakFile` reads the archive's embedded `Data::PakCatalog`; callers do not
pass an external manifest. Declared base records must match the contiguous
suffix of layers immediately below the patch, comparing SourceKey, content
version and catalog digest in order. Additional lower-priority layers are
allowed. A cumulative patch replaces earlier patches built against the same
original base. There are no compatibility opt-outs.

A pak's dependency records state what it requires of other mounts, not which
paks it was built against. Each requirement, an asset with its type or a texture
key, resolves over the layers below the pak by the
[precedence policy](#precedence-policy), loose roots included, with deletions
terminal. It holds when the providing layer has the required type and the
providing entry's virtual path lies under the required mount. Other layers may
sit between the pak and its providers.

Validate before changing the active mount set. Install source identity and
embedded deletion records together. Mounting, refreshing or retiring a layer
checks the bases and the requirements of every pak in the resulting stack, so
changing a lower layer preserves those of the paks above it: a generation that
alone meets a requirement stays mounted. Reject incompatible asset-type
overrides.

A loose cooked root also records what its assets require of other mounts, and
the same rule checks it, but an unmet requirement does not refuse the root: the
loader mounts it and logs a warning.

A non-nil SourceKey names one mounted source. Mounting a second source with the
SourceKey of another mounted source is a `SourceKeyConflictError` naming both;
refreshing the same source keeps its SourceKey.

New asset graphs capture one immutable ordered layer view; all dependencies
share that view, textures named by key included. Existing objects retain their
exact bindings. The cache identity of an asset that binds others by key includes
the binding view, as does that of every scene, whose physics sidecar is searched
in the view. Other assets keep their cache identity when the mounts change, and
physical resource identity remains source-local. See
[published generations](loose-cooked-content.md#published-generations).

## Diagnostics

- When a higher-priority virtual-path mapping masks a lower-priority one that
  leads to another key, path lookup emits a collision warning with winner/masked
  source IDs and keys. An override keeps the key, so it warns of nothing.
- Invalid patch baselines are errors; mounting leaves the previous view usable.
- Unmet requirements of a pak are a `DependencyRequirementError` that names it
  and each failed requirement: missing, tombstoned, of another type or under
  another mount. Mounting leaves the previous view usable.
