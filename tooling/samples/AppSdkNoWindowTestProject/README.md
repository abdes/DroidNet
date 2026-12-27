# WinUI test project without a window

For tests that need WinUI and its UI thread, but no control on screen:
converters, dependency properties, view logic. `ConverterTest.cs` is an example.

Create, build and run it as
[the template with a window](../AppSdkWinUITestProject/README.md) says. It is
the same host, with two differences:

- Use `[UITestMethod]` when the test must run on the UI thread, and
  `[TestMethod]` when it need not.
- No window opens, as long as no test loads content.

When a test needs layout, focus, a template or the loaded event, write it in the
same project as the other template shows. The host is the same.
