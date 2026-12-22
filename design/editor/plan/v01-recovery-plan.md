# V0.1 recovery plan

Status: `done`

Last updated: 2026-12-22

## Purpose

This plan ordered the last five engine review sets, all remediated since, with
the slices of
[portable references](../../../projects/Oxygen.Engine/design/proposals/portable-references/plan.md)
they had to fit between. It is the record of that work: what each step proved,
and by which commits. What comes next is in the
[editor's roadmap](../../../projects/Oxygen.Editor/ROADMAP.md).

## Where things stand

Checked against the code and git on 2026-11-07, without building or running
anything. The review sets and the branch were brought up to date from git on
2026-12-22.

| Work                          | State                                                                                                                                             |
| ----------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------- |
| R1 to R9, R11, R12, R16       | Remediated, from their commits. R1, R2 and R7 have no written record of which findings closed, and findings were not rechecked one by one.        |
| R15                           | Remediated (step 3): ab9771afe, 6842e6cbb, 4dbd5f3ef.                                                                                             |
| R13                           | Remediated (step 5): 43c5aadeb, a64cf7359, b929df861, 8941aa806, dc8060cbe. Deferred: #132 to #137.                                               |
| R10                           | Remediated (step 6): f466297d3, 4dd80dfe5, f3c3614c7, 842642a52, eca1a8cf5.                                                                       |
| R14                           | Remediated (step 7): 7c32371b4, 9f12484b8, 59dfab384, b1aa3e954.                                                                                  |
| R17                           | Remediated (step 8): 08454dd3c, f0e29e93a, 233acc9d2, 9312aa0f7, b1cf7988c, 0fc5114bf, 7b6d220b0, 0bf0de990.                                      |
| Texture slots S1 to S4        | Committed and on `master`; #113 and #107 closed.                                                                                                  |
| Portable references S0 to S13 | Committed. S7 to S9 listed failures owned by later slices.                                                                                        |
| Portable references S14, S15  | Committed and proven by step 1 (7ab45e4fb).                                                                                                       |
| Portable references S18       | Committed.                                                                                                                                        |
| Portable references S19       | Script exists and the owner's projects are migrated. Everything else in the slice is open.                                                        |
| Portable references S16       | Committed and proven by step 4 (5eb085d81).                                                                                                       |
| Portable references S20       | S20a done (step 2). S20b, the studio tests, waits for S19.                                                                                        |
| Portable references S17, S21  | Not started.                                                                                                                                      |
| ContentPipeline integration   | 60 of 578 fail. 18 of them mostly report only an unpublished cook, so their cause is unknown. Last run before S14's final fixes; not run for S15. |
| Branch                        | `master` has steps 1 to 6 and is pushed. Steps 7 and 8 are on `feature/81-source-mounts`, not pushed.                                             |

## Order

| Step | Work                              | Why it is here                                                                                  | Estimated sessions | State | Sessions used | Proof                                                                                                                                                                                                                                                                                                                      |
| ---- | --------------------------------- | ----------------------------------------------------------------------------------------------- | ------------------ | ----- | ------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| 1    | Prove S14 and S15                 | Nothing more is built on unproven work.                                                         | 1                  | Done  | 1             | 7ab45e4fb: ContentExplorer UI 60/60, LivePreview Unit.UI 6/6, CookedInspector Unit.UI 3/3, Problems 18/18; owner checked Add library and Retarget                                                                                                                                                                          |
| 2    | S20a: the 60 integration failures | They may hide product defects in S7 to S15. Once green, the editor lanes gate every later step. | 2 to 3             | Done  | 1             | e0685781b, 5051a1947, 56f44d0cc, c729529f2: ContentPipeline Integration 574/576 (2 script-library tests to step 4), Unit 275/275, Models 86/86, Managed.Assets 245/245, analyzers clean; Cooker Release and Debug all pass                                                                                                 |
| 3    | R15 review and remediation        | S16 builds on the pak tools.                                                                    | 4 to 6             | Done  | 1             | ab9771afe, 6842e6cbb, 4dbd5f3ef (Release): PakTool 25/25 + 42/42, Cooker Pak 15/15 + 109/109, Cooker Testing 87/87, AssetLoader 115/115, Inspector 35/35, PakDump 2/2; Showcase recook 220/220, pak 346 assets, 22/22 scenes played                                                                                        |
| 4    | S16 pak build                     | Follows R15 while it is fresh.                                                                  | 1                  | Done  | 1             | 5eb085d81 (Debug): ContentPipeline Integration 577/577, Unit 297/297, Projects 149/149, Managed.Assets 245/245, Managed.Core 158/158, ContentExplorer 84/84 + UI 77/77, Cooking Unit 20/20 + Unit.UI 32/32, analyzers clean; owner ran Build pak on F1 Validation                                                          |
| 5    | R13 review and remediation        | S19 cooks scenes and physics.                                                                   | 3 to 5             | Done  | 1             | 43c5aadeb, a64cf7359, b929df861, 8941aa806, dc8060cbe (Release): Cooker and Data 26/26 lanes; ContentPipeline Unit 275/275; Showcase recook 232/232, pak 0 warnings, 22/22 scenes played; deferred #132 to #137                                                                                                            |
| 6    | R10 review and remediation        | S19 cooks textures. It also covers the new DDS decoder.                                         | 3 to 5             | Done  | 1             | f466297d3, 4dd80dfe5, f3c3614c7, 842642a52, 9f2c012d1, eca1a8cf5 (Release): Cooker, Content and Data 40/40 lanes; Showcase clean recook of 23 examples, pak 0 warnings, 23/23 scenes played from the pak with 0 load issues; TexturePrecision ramps checked; editor solution built, Managed.Assets 246/246, Textures 42/42 |
| 7    | R14 review and remediation        | S19 cooks scripts and input.                                                                    | 2 to 3             | Done  | 1             | 7c32371b4, 9f12484b8, 59dfab384, b1aa3e954, 0cb80625c (Release): Cooker, Content and Data 40/40 lanes; Showcase clean recook 237/237, pak 0 warnings, 23/23 scenes played from the pak with 0 load issues; Managed.Assets 246/246 on the new SDK                                                                           |
| 8    | R17 review and remediation        | Last review, so it sees the kits after the other remediations changed them.                     | 2 to 3             | Done  | 8             | 08454dd3c, f0e29e93a, 233acc9d2, 9312aa0f7, b1cf7988c, 0fc5114bf, 7b6d220b0, 0bf0de990 (Release): Cooker, Content, Data, Scene, Serio and DemoShell lanes pass; Showcase clean recook with the 360 assets' digests unchanged, pak 0 warnings, 23/23 scenes played from the pak with 0 load issues                          |
| 13   | Merge to `master`                 | The plan's condition: every lane of every touched module passes.                                | 0                  | Done  | 0             | Owner-requested fast-forward of `master` to eca1a8cf5 after step 6, pushed (225 commits); steps 7 to 12 reach `master` by later merges                                                                                                                                                                                     |

A step is `Done` only when its row's Proof names its commits and the lanes that
passed, with their counts.

## Steps

### 1. Prove S14 and S15

- Run the ContentExplorer UI, LivePreview Unit.UI, CookedInspector Unit.UI and
  Problems lanes once, with windows on Display 2, and fix what fails.
- Add a test that invokes the Import menu command, which S13 left untested.
- `UnavailableMountTreeItemAdapter`: S14 says to delete the binary adapter, and
  the class now shows Not bound, Invalid and missing. Decide from the design,
  then change the code or the plan's text so the two agree.
- Check whether ED-M09 item 17.7's consumers are done, since later commits moved
  cooked content onto Serio. Correct its row, and its "Next" line.

Done when these lanes pass and the owner has checked Add library and Retarget in
the editor.

### 2. S20a: the 60 integration failures

S20 is split, because only its studio tests need S19. This step is everything in
S20 except those tests.

- Run ContentPipeline integration once and classify every failure against the
  plan's test impact table.
- A product defect is fixed here, in the slice's module, with a test at the
  lowest level that reaches it.
- Fixtures move onto the S1 writers, with their remaining inline JSON.

Done when every windowless and WinUI lane of every touched module passes, and
the managed analyzers are clean. The owner runs the analyzer pass from a command
I give. From here on, a failing editor lane stops the step that caused it.

### 3 and 5 to 8. Review and remediation

Each set follows the same steps:

1. Check the set's section against the code, correct it, and give the owner one
   complete prompt.
2. Verify each finding of the report against the code.
3. Make the engineering decisions. Only UX decisions go to the owner.
4. Fix in slices. Each ends with its lanes passing, the SDK installed, and the
   Showcase recooked, packed and played.

Prompts can go out together, so reports wait in hand. Remediation runs one set
at a time.

Assigned to these steps:

- Step 3: `--non-deterministic` changes nothing beyond the report, and PakDump
  has no tests. Both are checked if the report does not raise them.
- Step 6, fixed without waiting for the report: volume textures import but
  `GenerateChain3D` copies mip 0 instead of downsampling depth, and
  `ConvertToWorkingFormat` keeps a stale unused-parameter TODO. Sponza's FBX
  patches were fixed in step 5 (dc8060cbe).

### 4. S16 pak build

As the plan states: `PakBuildService`, the mount pre-check, the cook before
packing, the dialog and the Cook button's command. It also makes the two
ContentPipeline integration tests of the script library pass; that library is a
pak, so S20a handed them here on the owner's decision.
