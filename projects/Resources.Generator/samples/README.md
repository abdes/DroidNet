# Resources.Generator sample app

This minimal sample demonstrates using the `DroidNet.Resources.Generator` source
generator. It shows how to:

- Reference the generator as an analyzer project reference
- Reference the runtime `DroidNet.Resources` project so the generator picks up
  `ResourceExtensions`
- Use the generated `L()` extension method from the generated namespace

To build and run the sample:

```pwsh
./tooling/Build.ps1 -Solution projects/Resources.Generator/samples/app/src/Resources.Generator.Sample.csproj
dotnet run --no-build --project projects/Resources.Generator/samples/app/src/Resources.Generator.Sample.csproj
```
