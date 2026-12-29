# Problems panel

- **Purpose:** How the Problems panel tells the author what is wrong in the
  project, and lets them fix it there.
- **Status:** Built.
- **Reviewed:** Not yet

[Scenarios](#scenarios) · [What a row says](#what-a-row-says) ·
[The rows](#the-rows) · [Behavior](#behavior) · [Structure](#structure) ·
[Decisions](#decisions)

## Scenarios

- An author opens a project after updating the editor. Three of their models
  need to be imported again. They read that in one sentence, see that their
  settings are kept, and repair all three with one click.
- An author moved a chair in File Explorer, and forty nodes of six scenes lost
  it. They pick the chair where it is now, once.
- A script fails while the scene runs. The author reads what happened, opens the
  file at the line, or sees the node in its scene.

## What a row says

A row is a card, as in the Windows Settings app. It stands for one **cause**,
whatever the number of problems it explains. It says, from left to right:

- **How serious it is**, as an icon: an error is something that does not work, a
  warning something that is not as authored or that one action repairs.
- **What is wrong**, as a sentence in the author's words. It wraps and is never
  cut off. A message of the engine, the cook or a checker is theirs, word for
  word. The panel writes the sentence only for what the editor itself found.
- **Where it is and what it means**, in a quieter second line.
- **What fixes it**, as a button.
- An arrow, when there is more to see. A click anywhere on the header opens the
  card, and the details are part of it.

What a cause groups, such as models or places, is a list of items under the
header, each with its own fix. Words, buttons and arrows make the same three
columns in every header and item. Whatever else an item can do is in its **…**
menu. Only the icons have a colour, so that the severity is what stands out.

The expanded row of a diagnostic shows it **whole and as its producer renders
it**, with its code and place. The panel may give it a font or colours. It never
rewords, shortens or leaves out any of it. _Copy details_ in the row's menu
copies the same text of every problem of the row.

[Mockup](mockups/problems-panel.html) (interactive: open it in a browser).

## The rows

| Cause                                              | Action             | Expanded                                    |
| -------------------------------------------------- | ------------------ | ------------------------------------------- |
| A problem at a line of a script or an input source | Open               | The diagnostic, whole, and its explanation  |
| A problem at a node of a scene                     | Show in scene      | The diagnostic, whole, and its explanation  |
| An asset that is missing                           | _Pick another…_    | Each place that uses it, with its own pick  |
| Models that importing again repairs                | Reimport all       | Each model with its reason and own Reimport |
| A model whose import settings are lost             | _Choose settings…_ | Nothing                                     |

A model's row says whether the settings the author chose are kept.
[Content pipeline](../assets/content-pipeline.md), section 17, says what is
kept.

## Behavior

- **Order.** Errors come first, then warnings, each by file and line.
- **Counts.** The tab title and the two filters count causes, not problems, so
  that they match what the list shows. The filters hide errors or warnings; the
  counts stay.
- **Repairs.** While a row's problems are being repaired, it shows the progress
  in place of its actions. What is repaired leaves the list; what fails stays
  with its reason. The line under the list says what the last action did, or why
  it did nothing.
- **Stability.** A row stays the same row while its cause lasts: what is
  expanded and the focus survive an update of other files.
- **Keyboard.** Tab goes from card to card, through the header, its action and
  its items. Enter and Space open the header or do the action.
- **Asked for.** A script slot's badge and a model's editor show their problems
  here: the row comes into view, expanded, or the list shows one file's problems
  until the author shows all.
- A save never brings the panel forward. An error of the running scene does.

## Structure

```mermaid
flowchart LR
  sources["IAssetProblemSource<br/>of each module"] --> list[ProblemsViewModel]
  list --> rows["ProblemRows<br/>one per cause"]
  rows --> factory[ProblemRowFactory]
  factory --> row["ProblemRow<br/>and its kinds"]
  row -->|repairs through| ports["Ports of the<br/>owning modules"]
  row --> view["IssueRow<br/>shared control"]
```

- `ProblemsViewModel` owns the panel: its filters and counts.
- `ProblemRowFactory` alone decides which problems have one cause and which row
  stands for it. `ProblemRows` keeps the rows while their causes last.
- Each kind of `ProblemRow` owns its words and its commands. A new kind of
  problem needs a new row only when it has an action of its own.
- `IssueRow`, in `Oxygen.Editor.Controls`, is the card: words, icon, actions,
  progress and details, without knowing what they are about. `IssueItem` is an
  item of its details. The Cooking panel's issues use it too.
- The panel produces no problems. A module lists its own as an
  `IAssetProblemSource`, and repairs them behind its own port.

## Decisions

| Decision                                      | Why                                                                                                       | Rejected                                                                                                                                           |
| --------------------------------------------- | --------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------- |
| One row for a cause                           | Forty broken references to one moved asset are one thing to fix                                           | A row for each problem under a header for each file: the author reads the same sentence many times, under the names of files they did not write    |
| The action is on the row                      | The author sees what to do without selecting first                                                        | A pane beside the list with the actions of the selected row: the fix is far from the problem, and the pane takes the width that the sentences need |
| A card that opens, as in Windows Settings     | Authors know it, and what is in the details visibly belongs to its header                                 | Flat rows with details under them, which read as more rows; WinUI's `Expander`, which has no form for a card that has actions and nothing to open  |
| The editor's own words are the author's       | Someone who builds a scene does not know the codes, and the diagnostic is one click away, whole           | The code first on each row; rewording what the engine or the cook reports, which hides what it said                                                |
| A failed reimport is a problem of the project | It is true until a reimport succeeds, whoever asked for it, and otherwise only its cook run would show it | A message in the panel that asked for it, which is gone at the next action                                                                         |
