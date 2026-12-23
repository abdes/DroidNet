# PakTool

`Oxygen.Cooker.PakTool` packs cooked content into a pak, the file that a game
ships and the engine mounts, or into a patch of paks that were shipped before.
It is for whoever releases content, and for build machines. Cook the content
first, with [ImportTool](../ImportTool/README.md).

Every command, option and exit code is explained by the tool itself:

```powershell
Oxygen.Cooker.PakTool --help
Oxygen.Cooker.PakTool build --help
Oxygen.Cooker.PakTool patch --help
```

This page shows what to do in common situations, and what to know before the
first release. The tool is in the `bin` folder of the SDK, or of a build of the
target `oxygen-cooker-paktool`.

## Release a game

You have a cooked folder, `.cooked/Game`, which uses shapes and materials of the
engine.

1. Make a source key for the game's pak, once, and keep it with the project:

   ```powershell
   [guid]::CreateVersion7().ToString()
   ```

2. Build the pak. `engine.pak` is in `share/oxygen` of the SDK:

   ```powershell
   Oxygen.Cooker.PakTool build `
     --loose-source .cooked/Game `
     --dependency-pak share/oxygen/engine.pak `
     --out release/1/game.pak `
     --catalog-out release/1/game.catalog.json `
     --manifest-out release/1/game.manifest.json `
     --content-version 1 `
     --source-key 018f8f8f-1234-7abc-8def-0123456789ab
   ```

3. Keep `game.pak` for as long as you may want to patch it. A patch needs this
   exact file, and nothing else can replace it.

The game must mount `engine.pak` first, then `game.pak`.

To see this with real content, run `Tools/pak` of
[RenderScene](../../../../../Examples/RenderScene/README.md#cook-package-and-play-the-examples).

## Patch a released game

Correct and cook the content as usual, then compare the whole cooked folder with
the released pak:

```powershell
Oxygen.Cooker.PakTool patch `
  --loose-source .cooked/Game `
  --base-pak release/1/game.pak `
  --dependency-pak share/oxygen/engine.pak `
  --out release/2/patch-1.pak `
  --catalog-out release/2/patch-1.catalog.json `
  --manifest-out release/2/patch-1.manifest.json `
  --content-version 2 `
  --source-key 018f8f8f-1234-7abc-8def-0123456789ac
```

Look at the counts in the line `paktool.summary` before you ship:

- `patch_replaced` and `patch_created` should be about what you changed. If they
  are much larger, the content was cooked with other settings or by another
  version of the tools.
- `patch_deleted` must be what you removed. **The folder must hold all the
  content, not only the changes.** What is missing in it is deleted from the
  game.

The game mounts the patch directly above `game.pak`.

## Patch a second time

Choose what the players have to keep:

| You want                              | Give as `--base-pak`           | The players keep            |
| ------------------------------------- | ------------------------------ | --------------------------- |
| Small downloads                       | `game.pak`, then `patch-1.pak` | The game and all patches    |
| Only one patch, which grows each time | `game.pak`                     | The game and the last patch |

In the second case the new patch replaces the first one. Do not mount both.

## Turn the game and its patches into a new release

Pack the paks themselves, in the order in which they are mounted:

```powershell
Oxygen.Cooker.PakTool build `
  --pak-source release/1/game.pak --pak-source release/2/patch-1.pak `
  --dependency-pak share/oxygen/engine.pak `
  --out release/3/game.pak --catalog-out release/3/game.catalog.json `
  --content-version 3 `
  --source-key 018f8f8f-1234-7abc-8def-0123456789ad
```

The old patches do not fit the new pak.

## Ship scripts that are still files

A cooked script can name its source file instead of holding it, so that you see
a change while the game runs. PakTool puts these sources into the pak. Tell it
where the source mount of the scripts is, in one of these ways:

- `--mount Game=Content` names the folder;
- `--root .` uses the `.mounts.json` of the project, as ImportTool does.

A script that is already in the cooked content is taken as it was cooked. If you
changed it since, cook it again first.

## Run it on a build machine

Add `--diagnostics-file release/report.json --quiet --no-color`, and check the
exit code before you read the report. The report holds the errors with their
codes, what was published, the counts and the times.

- Delete the report of the last run first. A run that is refused before it
  starts (exit code 2) can leave the old one there.
- Exit code 4 can also mean that the pak was published but the report could not
  be written. The error says which of the two it was.
- Two runs at the same time need different output files.

## What to know

- **Source keys.** The key says which pak it is. The game mounts each key only
  once, so two paks that are mounted together need different ones, and each
  patch has its own. A new build of the same pak keeps its key.
- **A rebuilt base breaks its patches.** A patch fits the exact pak it was
  compared with, not another one with the same version number.
- **A rebuilt dependency breaks nothing**, as long as it still holds what the
  game uses. If not, the game refuses to mount and names what is missing.
- **One pak, one mount.** Content of `/Game` and of `/Props` needs two paks, one
  of them with the other as its dependency.
- **`.previous` files.** They exist only while files are replaced. If one stays,
  an earlier version could not be put back: the error says why. Do not delete it
  before you have a good release again.
- **The JSON files are for you.** The game and later patches read the catalog
  inside the pak.

## Where to go next

- [Packaging content](../../../../../design/content/packaging/README.md): why it
  works like this, and what happens in each case.
- [Patch resolution](../../../../../design/content/patch-resolution.md): how the
  engine decides which mounted pak wins, and when it refuses one.
- [PakDump](../PakDump/README.md): shows what is in a pak.
- The schemas of the [catalog](../../Pak/Schemas/oxygen.pak-catalog.schema.json)
  and of the [report](Schemas/oxygen.pak-build-report.schema.json).
