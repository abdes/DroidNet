# Model imports

- **Purpose:** How a model stays the same model when its file changes, moves or
  is imported again, and how one of its imports becomes the current one.
- **Status:** Built.
- **Reviewed:** 2026-12-23

[Why](#why) · [What happens](#what-happens) · [The idea](#the-idea) ·
[Terms](#terms) · [Design](#design) · [Decisions](#decisions) ·
[Limits](#limits)

This is the part of [importing content](README.md) that remembers. A model has a
small file of its own, its import record. It says which source file the model
comes from and with which settings, and what earlier imports have established.
With it, the ship keeps its identity and that of its parts, even if the artist
moves the file. A host can also keep each import in a folder of its own and
switch from one to the next in a single step.

## Why

The harbour refers to the lantern of the ship: there, it is lit. A week later
the artist exports the ship again. Is the lantern in the new file the same
lantern? The file does not say. It has names and an order, and both have changed
a little.

The artist then puts the file into another folder. For the computer, this is a
file that it has never seen. If it becomes a new ship, the harbour keeps the old
one, and the lantern of the new one is dark.

A third case: the artist imports the ship again while the harbour is being
drawn. Reading the ship's meshes takes a while. For that long, the old files
must stay as they are, although they are no longer the newest.

## What happens

The numbers `S` are those of the [introduction](README.md#what-happens).

| #   | Situation                                            | What the artist sees                                                                                     |
| --- | ---------------------------------------------------- | -------------------------------------------------------------------------------------------------------- |
| I1  | A model is imported for the first time               | A record appears in the project, at the place that gives the model its identity.                         |
| I2  | The file has changed, and the ship is imported again | The same settings, the same identities. The report lists the nodes that are new and those that are gone. |
| S14 | The file was moved, and nothing else changed         | It is recognised by its content. `import.source_relocated` says so.                                      |
| I3  | The file was moved and changed                       | It is a new model. A warning names the old one and how to connect them.                                  |
| I4  | A copy of the file is imported as another model      | It is a new model. A note names the first one.                                                           |
| I5  | Two missing files had the same content as this one   | None is chosen. A warning lists them, and the artist chooses.                                            |
| I6  | A node was renamed in the source                     | It is a new node, unless the record says that it continues the old one.                                  |
| I7  | The recorded file is gone                            | `import.source_missing`, with the path and how to connect another file.                                  |
| I8  | The import fails or is cancelled                     | The record is unchanged, and the earlier import is still the current one.                                |
| I9  | Someone changed the settings while the import ran    | `import.model_record_changed`. The result belongs to settings that no longer count.                      |
| I10 | A record was copied together with the model          | Two models would have one identity. Both are named in `import.model_record_duplicate`.                   |
| I11 | The power fails between two imports                  | The current import is still there and complete.                                                          |

## The idea

**A model is not its file. It is its record. The file is what the record points
at today.**

- Where the record lies is the identity of the model.
- An identifier inside the record never changes. The identities of all parts are
  made from it.
- Which import is the current one is written elsewhere. It belongs to the
  machine, and the record belongs to the project.

```mermaid
flowchart LR
  file[("Ship.glb")]
  record[("Record<br/>of the ship")]
  subgraph generations["Imports of the ship"]
    old[("Earlier")]
    new[("Current")]
  end
  head[("Which is<br/>current")]
  record -->|comes from| file
  record -.->|identifier| generations
  head --> new
```

## Terms

- **Model import record**: the file `<model>.import.json`. The model
  `/Content/Models/Ship.glb` has the record `Models/Ship.glb.import.json` in the
  folder of the mount `Content`.
- **Source identity**: the identifier inside the record. It is made once, with
  the record.
- **Fingerprint**: size and SHA-256 of the files that the last import read.
- **Anchor**: the path of names from the root of the model to a node, such as
  `Deck/Mast/Lantern`.
- **Generation**: a folder with the result of one import. It is written once and
  never changed.
- **Head**: the file that names the current generation.
- **Host**: the program that keeps the generations: the import tool, the demo
  shell, or another one that publishes in its own way.

## Design

### Parts of this part

| Part                                                                              | It decides                                                | It refuses to                                         |
| --------------------------------------------------------------------------------- | --------------------------------------------------------- | ----------------------------------------------------- |
| [Record](../../../src/Oxygen/Cooker/Import/ModelImportRecord.h)                   | Which model a file is, and whether an attempt may publish | Accept a record that breaks its rules                 |
| [Job of the model](cooking-a-model.md)                                            | What is in the new generation                             | Write the record                                      |
| [Node identities](../../../src/Oxygen/Cooker/Import/Internal/ModelNodeIdentity.h) | Which node continues which                                | Give two nodes one identity                           |
| Host                                                                              | Where generations are kept, and when old ones may go      | Put them into the folders of the project's own output |

There is one reader and one writer of the record, and its
[schema](../../../src/Oxygen/Cooker/Import/Schemas/oxygen.model-import.schema.json)
belongs to the engine. Every program uses the same record of a model, so a model
does not change its identity with the program that imports it.

### What a record holds

| Field                                            | It says                                                    | Who decides it   |
| ------------------------------------------------ | ---------------------------------------------------------- | ---------------- |
| `source`                                         | The source file, relative to the record or by its mount    | The artist       |
| `settings`                                       | How to import it, in the words of an import manifest       | The artist       |
| `node_continuity`                                | That a node with a new name continues an old one           | The artist       |
| `source_identity`                                | The identifier from which all identities of parts are made | The first import |
| `surface_provenance`                             | Which surface of which geometry is which                   | Each import      |
| `published_nodes`, `new_nodes`, `vanished_nodes` | The nodes of the last import, and what has changed         | Each import      |
| `source_fingerprint`                             | What the last import read                                  | Each import      |

It does not hold its own identity, because its place already says it. Two
answers to one question would disagree one day. It does not hold a disk path
either, so it can be shared with the project. It does not name the current
generation: that is a fact of one machine.

### Finding the model of a file

When a file is imported without naming a record, the first line that fits
decides:

| Step | It finds                                                               | It means                                                      | Result                                                     |
| ---- | ---------------------------------------------------------------------- | ------------------------------------------------------------- | ---------------------------------------------------------- |
| 1    | A record at the identity that was asked for                            | The person names this model. Its file may be another one now. | That model, connected to this file                         |
| 2    | A record of another identity with this very file                       | A second model from the same file                             | A new model, and a note about the first                    |
| 3    | One record whose file is missing, and whose fingerprint fits this file | The file was moved                                            | That model, connected to this file. It keeps its identity. |
| 4    | Nothing                                                                | A new model                                                   | A new record, with a hint if the file looks familiar       |

The name comes first because it is what the person said. The content is used
only when the name says nothing, and then only as proof: the same bytes, and the
original gone. Being wrong here would put the changes made for one ship on
another. Not recognising a ship is less bad: it is seen at once, and naming the
model repairs it.

A record that cannot be read is skipped with a warning, so that one damaged file
does not stop the import of another model.

### The parts of a model keep their identity

The identity of a node is computed from the source identity and the anchor of
the node. Nothing else goes in, not the place of the model, nor the order in the
file. So the same node has the same identity at each import, on each machine.

- A node with a name of its own keeps its identity when others are added,
  removed or put in another order.
- Nodes that share a name, or have none, are told apart by their place among
  each other. When that changes, they swap identities. Every import warns about
  them (`import.node_names_ambiguous`), because only new names in the source can
  repair it.
- A renamed node has a new anchor. An entry in `node_continuity` says which one
  it continues. An entry that would give two nodes the same identity is dropped
  and reported.

### Surfaces keep their identity

A [surface](../../content/geometry-asset.md#surfaces) is a part of a mesh that
wears one material, such as the hull of the ship. It is known by the **name of
its material in the source file**. Neither points nor polygons count, nor the
values of the material, nor the order of anything. So the artist can model the
hull again, and what a scene decided for it stays.

| In the source                   | The surface is known as            |
| ------------------------------- | ---------------------------------- |
| A material with a name          | `Paint`                            |
| The same name again in one mesh | `Paint[2]`, counted in their order |
| A material without a name       | `#unnamed[1]`, counted             |
| No material                     | `#unassigned`                      |

At each import, this list is compared with the one in the record:

- **A name that was there before** keeps its identity.
- **One name gone and one new** is a renamed material, and keeps its identity.
  Artists do this when they clean up a `Material.001`.
- **Any other new name** gets an identity that is computed from the source
  identity, the anchor of the geometry and the name. So a name that was removed
  and comes back has the identity that it had. If a renamed surface holds it by
  now, the returning one gets another.

Every change is told (`import.surfaces_changed`). If something still names a
surface that is gone, a warning says so.

What this cannot know: if two materials are renamed at once, nothing says which
is which, so both are new. Two materials of one name swap when their order in
the mesh does. A mesh with another name is another geometry, and all its
surfaces are new. The
[guide of the import tool](../../../src/Oxygen/Cooker/Tools/ImportTool/README.md#model-import-records)
says how an artist avoids this.

The cooked geometry holds only the identities. The names are in the record,
which is written with the [publication](#from-one-generation-to-the-next) and
never by the cook.

### From one generation to the next

```mermaid
stateDiagram-v2
  [*] --> Reserved: import prepared
  Reserved --> Complete: cooked and checked
  Reserved --> Unused: failed or cancelled
  Complete --> Current: head names it
  Complete --> Unused: record has changed
  Current --> Replaced: a newer one is current
  Replaced --> [*]: no reader left
  Unused --> [*]: deleted later
```

1. **Prepare.** The record is read and checked, and an empty folder with a new
   name is reserved. The import remembers how the record and the head look now.
2. **Cook** into this folder. It has an index and tables of its own, so no other
   import can interfere.
3. **Validate** the whole result: every file is there with the right digest, and
   the geometries are the ones that the new record will describe.
4. **Check the sources** again.
5. **Compare.** If the record or the head is not as it was at step 1, the import
   fails.
6. **Write the record**, then **write the head**. The new generation is current.

The record comes first in step 6. If the power fails between the two, the old
generation is still current and complete, and the record knows a few nodes more.
The next import makes the same identities from it. The other way round, content
would be in use that the record knows nothing of.

One attempt can be handed in once. Two imports of the same ship can run at the
same time; the first to finish wins, and the other one fails at step 5.

A generation in use is protected by a
[lock on a file](../../../src/Oxygen/Serio/Docs/publication.md#file-locks) in
its folder, held by whoever reads or writes it, in any program. Old generations
are removed before the next import, or by a command: all that are not current
and that nobody holds.

### When the host publishes

A host that imports many things at once does not want a folder for each model.
It puts the model into a [batch](import-jobs.md#order-between-jobs) as a job
like any other, naming it by its identity. The source and the settings come from
the record.

The result then goes into the cooked root of the batch, and nothing writes the
record. Instead, the report holds the fields that the import has established.
The host writes them together with its own publication, or not at all. So the
record never says more than what is published.

## Decisions

| #   | Decision                                                               | Why                                                                                                                                                   | Rejected                                                                                                                   |
| --- | ---------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------- |
| D1  | The place of the record is the identity of the model                   | The file is found without a search, and moving it says what the person means.                                                                         | Write the identity into the file, or keep all records in one folder under a computed name.                                 |
| D2  | A source identity that is made once and never computed                 | It must survive every change of name, place and content.                                                                                              | Compute it from the path or the content of the source. Both change.                                                        |
| D3  | The record belongs to the project, the head to a machine               | Two people share the record. Each has imports of their own.                                                                                           | One file for both. Each import would change a shared file, only to say where a folder of this machine is.                  |
| D4  | A moved file is recognised only on proof                               | A wrong guess puts the changes of one model on another, and nobody notices.                                                                           | Guess from the name of the file. It is only a hint, and said as one.                                                       |
| D5  | A new folder for each import of a single model                         | The one in use never changes, so a reader needs no protection but a lock on the folder.                                                               | Change the folder in place. [Shared roots](../cooked-sources/root-publication.md) do that, and need leases for each index. |
| D6  | An import that lost the race fails                                     | Its settings may be out of date.                                                                                                                      | The last one wins. A slow import with old settings would replace a newer one.                                              |
| D7  | A surface is known by the name of its material                         | It is the only thing that stays when a mesh is modelled again. Unreal finds the materials of a mesh again in the same way (`FbxStaticMeshImport.cpp`) | By its place, or by its polygons. Both change with each export                                                             |
| D8  | Surfaces with equal materials stay apart, if the source has them apart | Someone may want to change one of them only                                                                                                           | Join them. The two could not be told apart again                                                                           |

## Limits

- An identity must lie in a [mount of sources](../../content/source-mounts.md),
  because that is where the record is written.
- Finding a moved file reads all records of the mounts, and the whole file once.
- A generation holds the complete model. Each import needs the space for one
  more until the old ones are removed.
