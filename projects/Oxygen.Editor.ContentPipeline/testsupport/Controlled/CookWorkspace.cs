// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using AwesomeAssertions;
using Microsoft.Extensions.Logging.Abstractions;
using Oxygen.Editor.ContentPipeline.Publication;
using Oxygen.Editor.ContentPipeline.Testing;
using Oxygen.Editor.Projects;
using Oxygen.Editor.Projects.Mounts;
using Oxygen.Editor.Projects.Testing;
using Oxygen.Editor.World;
using Oxygen.Editor.World.Serialization;
using Oxygen.Managed.Assets.Testing;
using Oxygen.Managed.Core;

namespace Oxygen.Editor.ContentPipeline.TestSupport;

internal sealed partial class CookWorkspace : IDisposable
{
    public CookWorkspace(IReadOnlyList<ProjectMount>? authoringMounts = null, IEngineContentPak? engineContent = null)
    {
        this.EngineContent = engineContent ?? new EngineContentPakFixture();
        this.Root = Path.Combine(Path.GetTempPath(), "oxygen-content-pipeline-service-tests", Guid.NewGuid().ToString("N"));
        var disk = new Testably.Abstractions.RealFileSystem();
        this.ProjectContext = (authoringMounts is null ? TestProject.Create(disk, this.Root) : TestProject.Create(disk, this.Root, authoringMounts)).Context;
        Directory.CreateDirectory(Path.Combine(this.Root, "Content", "Scenes"));
        Directory.CreateDirectory(Path.Combine(this.Root, "Content", "Materials"));
        this.Session = new TestSession(this.ProjectContext);
        this.Activate(this.ProjectContext);
        this.CookCoordinator = new ContentCookCoordinator(this.Session, NullLogger<ContentCookCoordinator>.Instance);
        this.Publication = new(this.CookCoordinator, this.Session, this.Files, this.Manager, this.EngineContent);
        this.Scene = new Scene { Name = "Main" };
        var producer = Path.Combine(this.Root, "producer.bin");
        File.WriteAllText(producer, "fixed test producer");
        this.Compatibility = new([new("test/producer", producer)]);
    }

    public string Root { get; }

    public DroidNet.Storage.Native.NativeAtomicFileStore Files { get; } = new(new Testably.Abstractions.RealFileSystem());

    public ProjectManagerService Manager { get; } = new(new DroidNet.Storage.Native.NativeStorageProvider(new Testably.Abstractions.RealFileSystem()));

    public CookPublicationService Publication { get; }

    /// <summary>Gets the engine content pak beneath the workspace's libraries: a declared fixture, or the installed pak for native cooks.</summary>
    public IEngineContentPak EngineContent { get; }

    public ProjectContext ProjectContext { get; }

    /// <summary>Gets the workspace project's session, which the session's services receive.</summary>
    public TestSession Session { get; }

    public ContentCookCoordinator CookCoordinator { get; }

    public Scene Scene { get; }

    public Oxygen.Managed.Core.Testing.TemporaryNativeArtifacts Compatibility { get; }

    /// <summary>Gets an opaque red material, the material the workspace's scenarios cook.</summary>
    /// <param name="identity">The material's identity.</param>
    /// <param name="name">The material's name.</param>
    /// <returns>The document.</returns>
    public static MaterialDocument RedMaterial(string identity, string name)
        => AuthoredFiles.Material(identity)
            .Set("/name", name)
            .Set("/alpha_mode", "opaque")
            .Set("/parameters", new System.Text.Json.Nodes.JsonObject
            {
                ["base_color"] = new System.Text.Json.Nodes.JsonArray(1, 0, 0, 1),
                ["metalness"] = 0,
                ["roughness"] = 0.5,
                ["double_sided"] = false,
            });

    public async Task SeedEmptyPublicationAsync(string mount, CancellationToken token)
    {
        var key = Guid.CreateVersion7();
        var root = CookPublicationPaths.Generation(this.Root, key);
        Directory.CreateDirectory(root);
        Oxygen.Testing.NativeInventoryFixture.WriteIndex(root, [], key);
        await File.WriteAllBytesAsync(Path.Combine(root, CookedGeneration.MarkerFileName), [], token).ConfigureAwait(false);
        var digest = Oxygen.Testing.NativeInventoryFixture.Read(root).IndexSha256;
        var document = new CookPublicationDocument(
            CookPublicationDocument.CurrentVersion,
            this.ProjectContext.ProjectId,
            Guid.NewGuid(),
            DateTimeOffset.UtcNow,
            CookPublicationDocument.ConfigurationIdentity(this.ProjectContext),
            [new(CookPublicationRootOwner.Project, mount, key, digest, LibraryPath: null)],
            [],
            CookInputs: null);
        var path = CookPublicationPaths.Document(this.Root, document.OperationId);
        Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        using var gate = await CookOutputLease.AcquireWriteAsync(this.ProjectContext.ProjectRoot, token).ConfigureAwait(false);
        var version = await this.Files.WriteAsync(path, System.Text.Json.JsonSerializer.SerializeToUtf8Bytes(document, CookPublicationDocument.JsonOptions), DroidNet.Storage.FileVersion.Missing, token).ConfigureAwait(false);
        var head = new CookPublicationHead(CookPublicationHead.CurrentVersion, document.OperationId, version.Sha256);
        _ = await this.Files.WriteAsync(CookPublicationPaths.Head(this.Root), System.Text.Json.JsonSerializer.SerializeToUtf8Bytes(head, CookPublicationDocument.JsonOptions), DroidNet.Storage.FileVersion.Missing, token).ConfigureAwait(false);
    }

    /// <summary>Saves the project with a changed configuration and gives it to the session, as a mount change does.</summary>
    /// <param name="context">The same project, changed.</param>
    public void Activate(ProjectContext context)
    {
        _ = TestProject.SaveProjectFile(context);
        if (!ReferenceEquals(context, this.Session.Context))
        {
            this.Session.ChangeContext(context);
        }
    }

    public string CookedRoot(string mount)
    {
        var head = System.Text.Json.JsonSerializer.Deserialize<CookPublicationHead>(File.ReadAllBytes(CookPublicationPaths.Head(this.Root)), CookPublicationDocument.JsonOptions)!;
        var document = System.Text.Json.JsonSerializer.Deserialize<CookPublicationDocument>(File.ReadAllBytes(CookPublicationPaths.Document(this.Root, head.PublicationId)), CookPublicationDocument.JsonOptions)!;
        return document.Roots.Single(root => root.Owner == CookPublicationRootOwner.Project && string.Equals(root.Name, mount, StringComparison.Ordinal)).ResolvePath(this.Root);
    }

    /// <summary>Gets the cooked descriptor at a virtual path, where its root's index places it.</summary>
    /// <param name="virtualPath">The virtual path, with or without its leading slash.</param>
    /// <returns>The descriptor's path: an asset's, or a named file's such as a texture's; a path that does not exist
    /// when the root indexes nothing there.</returns>
    public string CookedPath(string virtualPath)
    {
        var asset = AssetPath.Parse("/" + virtualPath.TrimStart('/'));
        var root = this.CookedRoot(asset.Mount);
        using var stream = File.OpenRead(Path.Combine(root, "container.index.bin"));
        var index = Oxygen.Managed.Assets.Persistence.LooseCooked.LooseCookedIndex.Read(stream);
        var relative = index.Assets.SingleOrDefault(entry => string.Equals(entry.VirtualPath, asset.VirtualPath, StringComparison.Ordinal))?.DescriptorRelativePath
            ?? index.Files.SingleOrDefault(file => string.Equals(file.VirtualPath, asset.VirtualPath, StringComparison.Ordinal))?.RelativePath;
        return Path.Combine(root, relative ?? Path.Combine("unindexed", asset.RelativePath));
    }

    public async Task<string> ExportRootAsync(string mount, CancellationToken token)
    {
        using var selected = await this.Publication.AcquireReadAsync(this.ProjectContext, token).ConfigureAwait(false);
        var source = selected.FindProjectRoot(mount)?.FullPath ?? throw new InvalidOperationException("Cook the fixture before exporting it.");
        var destination = Path.Combine(this.Root, "exports", mount);
        if (Directory.Exists(destination))
        {
            Directory.Delete(destination, recursive: true);
        }

        Directory.CreateDirectory(destination);
        foreach (var path in Directory.EnumerateFiles(source, "*", SearchOption.AllDirectories)
            .Where(static path => !string.Equals(Path.GetFileName(path), CookedGeneration.MarkerFileName, StringComparison.Ordinal)))
        {
            token.ThrowIfCancellationRequested();
            var target = Path.Combine(destination, Path.GetRelativePath(source, path));
            Directory.CreateDirectory(Path.GetDirectoryName(target)!);
            File.Copy(path, target);
        }

        return destination;
    }

    public void WriteText(string relativePath, string content)
    {
        var path = Path.Combine(this.Root, relativePath.Replace('/', Path.DirectorySeparatorChar));
        Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        File.WriteAllText(path, content);
    }

    /// <summary>Writes an opaque red material at a path below the project root.</summary>
    /// <param name="relativePath">The descriptor's path below the project root, in a mount of the same name.</param>
    /// <param name="name">The material's name.</param>
    public void WriteMaterial(string relativePath, string name)
        => this.WriteText(relativePath, RedMaterial("/" + relativePath[..^".json".Length], name).Text);

    /// <summary>Writes an authored document at its identity, in the folder its mount binds.</summary>
    /// <typeparam name="TSelf">The document's type.</typeparam>
    /// <param name="document">The document.</param>
    public void Write<TSelf>(AuthoredDocument<TSelf> document)
        where TSelf : AuthoredDocument<TSelf>
    {
        ArgumentNullException.ThrowIfNull(document);
        var mount = this.Session.Context.Mounts.Single(mount => string.Equals(mount.Name, document.Identity.Mount, StringComparison.Ordinal));
        var path = Path.Combine(mount.Location!.FullPath, document.Identity.RelativePath.Replace('/', Path.DirectorySeparatorChar) + ".json");
        Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        File.WriteAllBytes(path, document.Bytes);
    }

    public string ReadText(string relativePath)
    {
        var path = Path.Combine(this.Root, relativePath.Replace('/', Path.DirectorySeparatorChar));
        return File.ReadAllText(path);
    }

    public async Task WriteSceneAsync(string relativePath)
    {
        var path = Path.Combine(this.Root, relativePath.Replace('/', Path.DirectorySeparatorChar));
        Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        await File.WriteAllBytesAsync(path, SceneSerializer.Write(this.Scene, AssetPath.Parse("/" + relativePath[..^".json".Length]))).ConfigureAwait(false);
    }

    public void Dispose()
    {
        this.Session.End();
        this.CookCoordinator.Dispose();
        this.Session.Dispose();
        this.Compatibility.Dispose();
        if (Directory.Exists(this.Root))
        {
            Directory.Delete(this.Root, recursive: true);
        }
    }
}
