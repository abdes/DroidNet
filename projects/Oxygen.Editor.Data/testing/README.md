# Oxygen.Editor.Data.Testing

The test kit of `Oxygen.Editor.Data`: what other modules' tests use in place of
the editor's settings, instead of mocking `IEditorSettingsManager` in each test.
Only test projects reference it.

- `InMemoryEditorSettings` is an in-memory `IEditorSettingsManager`. What a
  service saves a test reads with `Stored`, and what a test puts there with
  `Store` the service loads. `BeforeLoad` holds a load until the test lets it
  go. A `KeptStates` over the same settings is the next start of the editor.
