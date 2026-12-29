# Oxygen.Editor.Problems

The Problems panel tells the author what is wrong in their project, whichever
module found it, and lets them fix it there. It shows one row for each cause,
with a sentence, where it is, and the action that repairs it.

A module lists its problems by implementing `IAssetProblemSource`
(`Oxygen.Managed.Assets`) and registering it in the session:

```csharp
scope.Register<ReferenceCheck>(Reuse.Singleton);
scope.RegisterMapping<IAssetProblemSource, ReferenceCheck>();
```

Its problems then show with their message, file and line, and open in the code
editor. Nothing else is needed, unless they have a repair of their own.

## How it works

- `ProblemsViewModel` follows every source and decides which rows show: the
  filters, the counts, the selection.
- `Rows/ProblemRowFactory` decides which problems have one cause and creates the
  row that stands for it. `Rows/ProblemRows` keeps each row while its cause
  lasts.
- Each kind of `Rows/ProblemRow` owns its words and commands. To give a new kind
  of problem an action of its own, add its row, its case in the factory, and the
  template of its actions in `ProblemsView.xaml`.
- `ProblemsView` composes `IssueRow` of
  [Oxygen.Editor.Controls](../Oxygen.Editor.Controls/README.md) with those
  templates.
- `ModelRepairs` and `RetargetServices` hold what the repairs use. The repairs
  themselves run in ContentPipeline.
- `ProblemsPresenter` keeps the counts in the tab title, brings the panel
  forward when the running scene reports an error, and implements the Shell's
  `IProblemReveal`, through which a script slot or a model's editor shows its
  problems here.

The [design](../Oxygen.Editor/design/application/problems-panel.md) has the
scenarios, what each row says and the decisions.
