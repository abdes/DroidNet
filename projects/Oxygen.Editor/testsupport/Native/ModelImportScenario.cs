// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
using Oxygen.Editor.ContentPipeline;
using Oxygen.Editor.Projects.Mounts;
using Oxygen.Editor.Projects.Testing;
using Oxygen.Managed.Core;

namespace Oxygen.Editor.TestSupport;

internal sealed class ModelImportScenario : DroidNet.Tests.VisualUserInterfaceTests
{
    private const string LibraryMount = "Library";

    internal static void InvokeImportButton(Button button)
    {
        _ = button.IsEnabled.Should().BeTrue();
        _ = button.Focus(FocusState.Programmatic);
        var peer = FrameworkElementAutomationPeer.FromElement(button) ?? new ButtonAutomationPeer(button);
        ((IInvokeProvider)peer.GetPattern(PatternInterface.Invoke)).Invoke();
    }

    internal static async Task<ContentCookResult> ImportTypedModelAsync(NativeSceneFixture fixture, CatalogWorkloadServices services, string format, CancellationToken cancellationToken, string mount = "Content")
    {
        var path = await WriteTypedModelSourceAsync(fixture, format, cancellationToken).ConfigureAwait(true);
        var result = await services.Pipeline.ImportSourceAsync(new(services.Session.Context, path, "Triangle", AssetPath.Create(mount, "Models")), cancellationToken).ConfigureAwait(true);
        _ = result.IsPublished.Should().BeTrue(string.Join(Environment.NewLine, result.Diagnostics.Select(static issue => issue.Message)));
        _ = result.CookedAssets.Should().Contain(asset => asset.Kind == ContentCookAssetKind.Scene);
        return result;
    }

    internal static async Task<string> WriteTypedModelSourceAsync(NativeSceneFixture fixture, string format, CancellationToken cancellationToken)
    {
        var path = fixture.ProjectRoot.Combine("Incoming").Combine("Triangle." + format).FullPath;
        _ = Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        var source = await File.ReadAllTextAsync(Path.Combine(AppContext.BaseDirectory, "Fixtures/static_textured_triangle." + format), cancellationToken).ConfigureAwait(true);
        if (string.Equals(format, "fbx", StringComparison.Ordinal))
        {
            // A mapped FBX slot takes its colour from the map alone, so the map goes to another slot than the colour.
            source = source
                .Replace("\"DiffuseColor\", \"Color\", \"\", \"A\",1,1,1", "\"DiffuseColor\", \"Color\", \"\", \"A\",0.8,0.2,0.1", StringComparison.Ordinal)
                .Replace("1005,1003,\"DiffuseColor\"", "1005,1003,\"EmissiveColor\"", StringComparison.Ordinal);
        }

        File.Copy(Path.Combine(AppContext.BaseDirectory, "Fixtures/static_textured_checker.png"), Path.Combine(Path.GetDirectoryName(path)!, "static_textured_checker.png"));
        await File.WriteAllTextAsync(path, source, cancellationToken).ConfigureAwait(true);
        return path;
    }

    internal static async Task<ContentCookResult> CreateImportedLibraryAsync(NativeSceneFixture consumer, CatalogWorkloadServices services, string format, CancellationToken cancellationToken)
    {
        var producer = new NativeSceneFixture(automatic: false);
        await using var lifetime = producer.ConfigureAwait(true);
        using var producerServices = new CatalogWorkloadServices(producer);

        // A library's one root is the name it is mounted with.
        _ = Directory.CreateDirectory(producer.ProjectRoot.Combine(LibraryMount).FullPath);
        await ChangeMountsAsync(producer, producerServices, [new(LibraryMount, MountKind.Source, LibraryMount)], cancellationToken).ConfigureAwait(true);
        var imported = await ImportTypedModelAsync(producer, producerServices, format, cancellationToken, LibraryMount).ConfigureAwait(true);
        using var publication = await producerServices.Publication.AcquireReadAsync(producerServices.Session.Context, cancellationToken).ConfigureAwait(true);
        var source = publication.FindProjectRoot(LibraryMount) ?? throw new InvalidOperationException("The library was not cooked.");
        var library = consumer.ProjectRoot.Combine(LibraryMount);
        foreach (var path in Directory.GetFiles(source.FullPath, "*", SearchOption.AllDirectories))
        {
            if (string.Equals(Path.GetFileName(path), ".generation.lock", StringComparison.Ordinal))
            {
                continue;
            }

            var target = Path.Combine(library.FullPath, Path.GetRelativePath(source.FullPath, path));
            _ = Directory.CreateDirectory(Path.GetDirectoryName(target)!);
            File.Copy(path, target);
        }

        await ChangeMountsAsync(consumer, services, [.. services.Session.Context.DeclaredMounts, new(LibraryMount, MountKind.Cooked, LibraryMount)], cancellationToken).ConfigureAwait(true);
        return imported;
    }

    private static async Task ChangeMountsAsync(NativeSceneFixture fixture, CatalogWorkloadServices services, IReadOnlyList<ProjectMount> mounts, CancellationToken cancellationToken)
    {
        var next = services.Session.Context with { Mounts = TestProject.Create(services.Session.Context.FileSystem, fixture.ProjectRoot.FullPath, mounts).Context.Mounts };
        var manager = new Oxygen.Editor.Projects.ProjectManagerService(services.Storage);
        var saved = await manager.LoadProjectInfoAsync(fixture.ProjectRoot.FullPath).ConfigureAwait(true) ?? throw new InvalidDataException("The project must be saved.");
        var updated = new Oxygen.Editor.Projects.ProjectInfo(next.ProjectId, next.Name, next.Category, next.ProjectRoot.FullPath, next.Thumbnail)
        {
            Mounts = [.. next.DeclaredMounts],
            CookedContentOrder = [.. next.CookedContentOrder],
        };
        await manager.SaveProjectInfoAsync(updated, saved, cancellationToken).ConfigureAwait(true);
        services.Sessions.ChangeContext(next);
    }
}
