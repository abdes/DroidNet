# WinUI test project

The template of every test project that needs WinUI. This one tests real
controls: layout, focus, templates, visual states and interaction.

When the tests need only the UI thread, start from
[the template without a window](../AppSdkNoWindowTestProject/README.md) instead.
[C# tests](../../../rules/csharp-tests.md) says how to write the tests.

## Create the project

1. Copy this folder to `projects/<Module>/tests/Unit.UI/`, or
   `tests/Integration.UI/` for integration tests. Leave out `README.md`,
   `Properties/GlobalSuppressions.cs` and `Properties/PublishProfiles/`.
2. Name the project `<Module>.Unit.UI.Tests.csproj`, or
   `<Module>.Integration.UI.Tests.csproj`. Change the assembly name and the
   namespaces, in `App.xaml` too.
3. Set `<DroidNetTestTier>` to `Unit` or `Integration` in the project. Without
   it, the tests count as `Unit`.
4. Reference the module under test. Add another package, such as Moq, only when
   a test needs it: the root configuration supplies the common ones.

Keep the import of `UITests.Shared.projitems` and
`[assembly: DoNotParallelize]`: the tests share one window.

## Write a test

Derive the class from `VisualUserInterfaceTests`, run the test on the UI thread
with `EnqueueAsync`, and await `LoadTestContentAsync` before you look at the
control:

```csharp
[TestMethod]
public Task ControlIsRealizedInTheSharedWindow() => EnqueueAsync(async () =>
{
    var grid = new Grid { Width = 160, Height = 80 };
    await LoadTestContentAsync(grid).ConfigureAwait(true);

    _ = grid.ActualWidth.Should().BeGreaterThan(0);
});
```

The shared host opens one window of 800×600 when a test first needs it, reuses
it for all of them, unloads its content after each test, and closes it at the
end. Do not create another application or window. Finding the tests opens none.

The host is unpackaged: it needs no manifest, logo or signing. Tests of the
package identity itself belong in a packaged integration project. Keep the
images and other resources that the tests use, and deploy them explicitly.

## Build and run

[Managed code](../../../rules/managed-code.md) has the commands, and what is
different for WinUI tests. The Test Explorer of Visual Studio uses the same
host.
