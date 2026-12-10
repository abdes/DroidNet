// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Buffers.Binary;
using System.Globalization;
using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;
using AwesomeAssertions;
using Oxygen.Editor.Projects.Mounts;
using Oxygen.Editor.Projects.Testing;
using Oxygen.Managed.Assets.Authoring.Textures;
using Oxygen.Managed.Assets.Testing;
using Oxygen.Managed.Core;
using Testably.Abstractions.Testing;

namespace Oxygen.Editor.Textures.Tests;

/// <summary>
/// Importing an image writes its descriptor in an own mount, naming an image in a mount where it is and copying one from
/// anywhere else in beside the descriptor; a refused request says
/// why with a <see cref="TextureImportCodes"/> code and leaves no file behind.
/// </summary>
[TestClass]
public sealed class TextureImportTests
{
    // The user picks images anywhere on disk, outside the project.
    private const string Outside = @"C:\Outside";
    private const string SharedMedia = @"D:\Media\Raw";

    private readonly MockFileSystem fileSystem = new();
    private readonly TestProject project;
    private readonly TextureImport import;

    public TextureImportTests()
    {
        this.project = TestProject.Create(this.fileSystem);
        this.import = new TextureImport(this.fileSystem);
        _ = this.fileSystem.Directory.CreateDirectory(Outside);
    }

    public TestContext TestContext { get; set; }

    [TestMethod]
    public async Task AnImportCopiesTheImageAndWritesTheNamedDescriptorWithTheReviewedSettings()
    {
        var image = this.WriteOutside("wood.PNG", [1, 2, 3]);

        var texture = await this.import.CreateAsync(this.Request(image, "/Content/Textures", "Wood"), this.TestContext.CancellationToken).ConfigureAwait(false);

        _ = texture.Should().Be(AssetPath.Parse("/Content/Textures/Wood.otex"), "the import names the texture, not its descriptor file");
        _ = (await this.fileSystem.File.ReadAllBytesAsync(this.project.PathOf("/Content/Textures/Wood.png").FullPath, this.TestContext.CancellationToken).ConfigureAwait(true)).Should().Equal([1, 2, 3]);
        using var descriptor = this.ReadJson("/Content/Textures/Wood.otex.json");
        _ = descriptor.RootElement.GetProperty("source").GetString().Should().Be("Wood.png");
        _ = descriptor.RootElement.GetProperty("intent").GetString().Should().Be("albedo");
        _ = descriptor.RootElement.GetProperty("decode").GetProperty("color_space").GetString().Should().Be("srgb");
        _ = descriptor.RootElement.GetProperty("output").GetProperty("format").GetString().Should().Be("rgba8_srgb");
    }

    /// <summary>Every format the cooker produces can be chosen, such as rgba16 for a 16-bit image.</summary>
    /// <returns>A task that completes when the import is checked.</returns>
    [TestMethod]
    public async Task AnImportOffersEveryFormatTheCookerProduces()
    {
        var image = this.WriteOutside("height.png", [1, 2, 3]);

        _ = await this.import.CreateAsync(this.Request(image, "/Content/Textures", "Height") with { ColorSpace = "linear", Format = "rgba16" }, this.TestContext.CancellationToken).ConfigureAwait(false);

        _ = TextureImport.Formats.Should().Equal(TextureSource.Formats);
        using var descriptor = this.ReadJson("/Content/Textures/Height.otex.json");
        _ = descriptor.RootElement.GetProperty("output").GetProperty("format").GetString().Should().Be("rgba16");
    }

    /// <summary>An image in an own mount is named where it is: nothing is copied, and the descriptor spells it relative.</summary>
    /// <returns>The asynchronous test.</returns>
    [TestMethod]
    public async Task AnImageInTheMountIsReferencedRelative()
    {
        var image = this.project.WriteFile("/Content/Media/Brick.png", [1, 2, 3]);

        var texture = await this.import.CreateAsync(this.Request(image.FullPath, "/Content/Textures", "Wall"), this.TestContext.CancellationToken).ConfigureAwait(false);

        _ = texture.Should().Be(AssetPath.Parse("/Content/Textures/Wall.otex"));
        using var descriptor = this.ReadJson("/Content/Textures/Wall.otex.json");
        _ = descriptor.RootElement.GetProperty("source").GetString().Should().Be("../Media/Brick.png");
        _ = this.fileSystem.File.Exists(this.project.PathOf("/Content/Textures/Wall.png").FullPath).Should().BeFalse();
    }

    /// <summary>D2: an image already beside the descriptor is its companion.</summary>
    /// <returns>The asynchronous test.</returns>
    [TestMethod]
    public async Task AnImageBesideTheDescriptorIsNamedByItsFileName()
    {
        var image = this.project.WriteFile("/Content/Textures/Brick.png", [1, 2, 3]);

        _ = await this.import.CreateAsync(this.Request(image.FullPath, "/Content/Textures", "Brick"), this.TestContext.CancellationToken).ConfigureAwait(false);

        using var descriptor = this.ReadJson("/Content/Textures/Brick.otex.json");
        _ = descriptor.RootElement.GetProperty("source").GetString().Should().Be("Brick.png");
    }

    /// <summary>An image in a shared mount is named by its virtual path and stays there; a name in use there is no collision.</summary>
    /// <returns>The asynchronous test.</returns>
    [TestMethod]
    public async Task AnImageInASharedMountIsReferencedAbsolute()
    {
        var shared = this.CreateProjectWithSharedMount();
        var image = Path.Combine(SharedMedia, "Brick.png");
        this.fileSystem.File.WriteAllBytes(image, [1, 2, 3]);
        var request = new TextureImportRequest(shared.Context, image, AssetPath.Parse("/Content/Textures"), "Brick", "albedo", "srgb", "rgba8_srgb");

        _ = this.import.IsTaken(this.import.ResolveTarget(request)).Should().BeFalse();
        _ = await this.import.CreateAsync(request, this.TestContext.CancellationToken).ConfigureAwait(false);

        using var descriptor = JsonDocument.Parse(this.fileSystem.File.ReadAllBytes(shared.PathOf("/Content/Textures/Brick.otex.json").FullPath));
        _ = descriptor.RootElement.GetProperty("source").GetString().Should().Be("/RawMedia/Brick.png");
        _ = this.fileSystem.File.Exists(shared.PathOf("/Content/Textures/Brick.png").FullPath).Should().BeFalse();
    }

    /// <summary>A destination in a shared mount is refused with its code and writes nothing.</summary>
    [TestMethod]
    public void ADestinationInASharedMountIsRefused()
    {
        var shared = this.CreateProjectWithSharedMount();
        var image = this.WriteOutside("sky.png", [1]);
        var request = new TextureImportRequest(shared.Context, image, AssetPath.Parse("/RawMedia/Textures"), "Sky", "albedo", "srgb", "rgba8_srgb");

        var resolve = () => this.import.ResolveTarget(request);

        _ = resolve.Should().Throw<TextureImportException>().Which.Code.Should().Be(TextureImportCodes.DestinationShared);
    }

    /// <summary>A six-face cube in a mount names its +X face, whichever face was selected; nothing is copied.</summary>
    /// <returns>The asynchronous test.</returns>
    [TestMethod]
    public async Task ASixFaceCubeInTheMountReferencesItsPositiveXFace()
    {
        foreach (var suffix in TextureImport.FaceSuffixes)
        {
            _ = this.project.WriteFile($"/Content/Media/sky{suffix}.hdr", Radiance(8, 8, suffix));
        }

        var request = this.Request(this.project.PathOf("/Content/Media/sky_ny.hdr").FullPath, "/Content/Sky", "Sky") with
        {
            Intent = "hdr_env",
            ColorSpace = "linear",
            Format = "rgba16f",
            Cube = new TextureCubeImport(CubeLayout.SixFaces),
        };

        _ = await this.import.CreateAsync(request, this.TestContext.CancellationToken).ConfigureAwait(false);

        using var descriptor = this.ReadJson("/Content/Sky/Sky.otex.json");
        _ = descriptor.RootElement.GetProperty("source").GetString().Should().Be("../Media/sky_px.hdr");
        _ = this.fileSystem.Directory.GetFiles(this.project.PathOf("/Content/Sky").FullPath).Should().ContainSingle();
    }

    [TestMethod]
    public async Task ANameInUseIsRefusedWithoutReplacingTheExistingTexture()
    {
        var image = this.WriteOutside("wood.tga", [9, 8, 7]);
        var existing = this.project.WriteFile("/Content/Textures/Wood.otex.json", "owned");

        var refusal = await RefusalOf(() => this.import.CreateAsync(this.Request(image, "/Content/Textures", "Wood"), this.TestContext.CancellationToken)).ConfigureAwait(false);

        _ = refusal.Should().Be(TextureImportCodes.NameTaken);
        _ = (await this.fileSystem.File.ReadAllTextAsync(existing.FullPath, this.TestContext.CancellationToken).ConfigureAwait(true)).Should().Be("owned");
        _ = this.fileSystem.Directory.GetFiles(existing.Parent!.FullPath).Should().ContainSingle();
    }

    [TestMethod]
    public async Task AMissingImageIsRefusedAndCanBeImportedOnceItExists()
    {
        var image = Path.Combine(Outside, "recovered.tga");
        var request = this.Request(image, "/Content/Textures", "Recovered") with { Intent = "normal", ColorSpace = "linear", Format = "bc7" };

        var refusal = await RefusalOf(() => this.import.CreateAsync(request, this.TestContext.CancellationToken)).ConfigureAwait(false);

        _ = refusal.Should().Be(TextureImportCodes.ImageMissing);
        _ = this.fileSystem.Directory.Exists(this.project.PathOf("/Content/Textures").FullPath).Should().BeFalse("a refused import creates no folder");

        _ = this.WriteOutside("recovered.tga", [4, 5, 6]);
        var texture = await this.import.CreateAsync(request, this.TestContext.CancellationToken).ConfigureAwait(false);

        _ = texture.Should().Be(AssetPath.Parse("/Content/Textures/Recovered.otex"));
        _ = this.fileSystem.File.Exists(this.project.PathOf("/Content/Textures/Recovered.otex.json").FullPath).Should().BeTrue();
    }

    [TestMethod]
    [DataRow("sky.gif", "/Content/Sky", "Sky", "albedo", 0, TextureImportCodes.ImageUnsupported)]
    [DataRow("sky.png", "/Content/Sky", "Sky/Bad", "albedo", 0, TextureImportCodes.NameInvalid)]
    [DataRow("sky.png", "/Content/Sky", "Sky", "diffuse", 0, TextureImportCodes.SettingsUnsupported)]
    [DataRow("sky.png", "/Content/Sky", "Sky", "hdr_env", -1, TextureImportCodes.FaceSizeInvalid)]
    [DataRow("sky.png", "/Engine/Sky", "Sky", "albedo", 0, TextureImportCodes.DestinationNotAuthoring)]
    [DataRow("sky.png", "/Content/SourceMedia/Sky", "Sky", "albedo", 0, TextureImportCodes.DestinationDerived)]
    public async Task ARefusedRequestSaysWhyAndWritesNothing(string imageName, string destination, string name, string intent, int panoramaFaceSize, string expected)
    {
        var image = this.WriteOutside(imageName, [1]);
        var request = this.Request(image, destination, name) with
        {
            Intent = intent,
            Cube = panoramaFaceSize != 0 ? new TextureCubeImport(CubeLayout.Panorama, panoramaFaceSize) : null,
        };

        var refusal = await RefusalOf(() => this.import.CreateAsync(request, this.TestContext.CancellationToken)).ConfigureAwait(false);

        _ = refusal.Should().Be(expected);
        _ = this.fileSystem.Directory.GetFiles(this.project.Root.FullPath, "*", SearchOption.AllDirectories).Should().BeEmpty();
    }

    [TestMethod]
    [DataRow("Sky.hdr", "rgba16f", """{ "equirect_to_cube": true, "cube_face_size": 512 }""", true, true)]
    [DataRow("Sky.hdr", "rgba32f", """{ "cubemap": true, "cube_layout": "hcross" }""", true, true)]
    [DataRow("Sky.png", "rgba8_srgb", """{ "cubemap": true, "cube_layout": "hstrip" }""", true, false)]
    [DataRow("Sky.hdr", "rgba16f", null, false, false)]
    [DataRow(null, "rgba16f", """{ "cubemap": true }""", false, false)]
    public void ATextureSaysWhetherItIsACubeAndKeepsRadiance(string? source, string format, string? cubeJson, bool cube, bool storesRadiance)
    {
        var document = AuthoredFiles.Texture("/Content/Sky.otex", source ?? string.Empty).Set("/output/format", format);
        if (source is null)
        {
            _ = document.Remove("/source");
        }

        if (cubeJson is not null)
        {
            _ = document.Set("/cube", JsonNode.Parse(cubeJson));
        }

        var descriptor = this.project.WriteFile("/Content/Sky.otex.json", document.Bytes);

        // A descriptor without a source image is no texture, so it is no cube either.
        var radiance = Texture.TryRead(this.fileSystem, descriptor, AssetPath.Parse("/Content/Sky.otex")) is { IsCube: true } texture ? texture.StoresRadiance : (bool?)null;

        _ = radiance.Should().Be(cube ? storesRadiance : null);
    }

    [TestMethod]
    [DataRow(new[] { "Grass.png", "Rock.png" }, true)]
    [DataRow(new[] { "Grass.png" }, false)]
    [DataRow(new[] { "Rock.png" }, false)]
    public void ATextureHasItsSourceImageOnlyWhenEveryImageExists(string[] existing, bool expected)
    {
        var descriptor = this.project.WriteFile("/Content/Textures/Terrain.otex.json", AuthoredFiles.Texture("/Content/Textures/Terrain.otex", "Grass.png").Append("/sources", new JsonObject { ["file"] = "../Shared/Rock.png", ["layer"] = 1 }).Bytes);
        if (existing.Contains("Grass.png"))
        {
            _ = this.project.WriteFile("/Content/Textures/Grass.png", [1]);
        }

        if (existing.Contains("Rock.png"))
        {
            _ = this.project.WriteFile("/Content/Shared/Rock.png", [2]);
        }

        var identity = AssetPath.Parse("/Content/Textures/Terrain.otex");
        _ = Texture.TryRead(this.fileSystem, descriptor, identity)!.HasSourceImage(this.project.Context, identity).Should().Be(expected);
    }

    [TestMethod]
    public async Task ASixFaceImportCopiesEveryFaceAndLetsTheCookerAssembleThem()
    {
        string[] names = ["posx", "negx", "posy", "negy", "posz", "negz"];
        foreach (var name in names)
        {
            _ = this.WriteOutside($"sky_{name}.hdr", Radiance(8, 8, name));
        }

        var selected = Path.Combine(Outside, "sky_negy.hdr");
        _ = this.import.FindCubeFaces(selected).Should().Equal(names.Select(name => Path.Combine(Outside, $"sky_{name}.hdr")));
        _ = TextureImport.StripFaceSuffix("sky_negy").Should().Be("sky");
        var request = this.Request(selected, "/Content/Sky", "Sky") with
        {
            Intent = "hdr_env",
            ColorSpace = "linear",
            Format = "rgba16f",
            Cube = new TextureCubeImport(CubeLayout.SixFaces),
        };

        _ = await this.import.CreateAsync(request, this.TestContext.CancellationToken).ConfigureAwait(false);

        var suffixes = TextureImport.FaceSuffixes;
        for (var face = 0; face < suffixes.Count; ++face)
        {
            var copied = await this.fileSystem.File.ReadAllTextAsync(this.project.PathOf($"/Content/Sky/Sky{suffixes[face]}.hdr").FullPath, this.TestContext.CancellationToken).ConfigureAwait(true);
            _ = copied.Should().EndWith(names[face]);
        }

        using var descriptor = this.ReadJson("/Content/Sky/Sky.otex.json");
        _ = descriptor.RootElement.GetProperty("source").GetString().Should().Be("Sky_px.hdr");
        _ = descriptor.RootElement.GetProperty("cube").GetProperty("cubemap").GetBoolean().Should().BeTrue();
        _ = descriptor.RootElement.GetProperty("cube").TryGetProperty("cube_layout", out _).Should().BeFalse();
    }

    [TestMethod]
    public void SixFacesOfDifferentSizesAreRefused()
    {
        foreach (var name in new[] { "px", "nx", "py", "ny", "pz", "nz" })
        {
            _ = this.WriteOutside($"sky_{name}.hdr", Radiance(8, string.Equals(name, "pz", StringComparison.Ordinal) ? 16 : 8, name));
        }

        var request = this.Request(Path.Combine(Outside, "sky_px.hdr"), "/Content/Sky", "Sky") with { Cube = new TextureCubeImport(CubeLayout.SixFaces) };

        var refusal = RefusalOf(() => this.import.ResolveTarget(request));

        _ = refusal.Should().Be(TextureImportCodes.CubeFacesMismatched);
    }

    [TestMethod]
    public void SixFaceImportNeedsAllSixFaces()
    {
        _ = this.WriteOutside("sky_px.hdr", Radiance(8, 8, "px"));
        var request = this.Request(Path.Combine(Outside, "sky_px.hdr"), "/Content/Sky", "Sky") with { Cube = new TextureCubeImport(CubeLayout.SixFaces) };

        var refusal = RefusalOf(() => this.import.ResolveTarget(request));

        _ = refusal.Should().Be(TextureImportCodes.CubeFacesIncomplete);
    }

    [TestMethod]
    public void ACrossLayoutRefusesAnImageThatIsNotExactlyItsFaceGrid()
    {
        var image = this.WriteOutside("diagram.hdr", Radiance(599, 451, string.Empty));
        var request = this.Request(image, "/Content/Sky", "Diagram") with { Cube = new TextureCubeImport(CubeLayout.HorizontalCross) };

        var refusal = RefusalOf(() => this.import.ResolveTarget(request));

        _ = refusal.Should().Be(TextureImportCodes.LayoutMismatch);
    }

    [TestMethod]
    [DataRow(1024, 512, CubeLayout.Panorama)]
    [DataRow(1536, 256, CubeLayout.HorizontalStrip)]
    [DataRow(256, 1536, CubeLayout.VerticalStrip)]
    [DataRow(1024, 768, CubeLayout.HorizontalCross)]
    [DataRow(768, 1024, CubeLayout.VerticalCross)]
    public void ACubeLayoutIsDetectedFromTheImageSize(int width, int height, CubeLayout expected)
    {
        var image = this.WriteOutside("sky.hdr", Radiance(width, height, string.Empty));

        var size = this.import.ReadDimensions(image);

        _ = size.Should().Be((width, height));
        _ = TextureImport.DetectCubeLayout(width, height).Should().Be(expected);
    }

    [TestMethod]
    [DataRow("lossy.webp", 300, 200)]
    [DataRow("lossless.webp", 1024, 16)]
    [DataRow("extended.webp", 4096, 2048)]
    [DataRow("basis.ktx2", 512, 256)]
    [DataRow("panorama.exr", 2048, 1024)]
    public void TheSizeIsReadFromWebpKtx2AndExrHeaders(string name, int width, int height)
    {
        var image = this.WriteOutside(name, Header(Path.GetFileNameWithoutExtension(name), width, height));

        _ = this.import.ReadDimensions(image).Should().Be((width, height));
    }

    [TestMethod]
    [DataRow("sky.hdr", true)]
    [DataRow("sky.EXR", true)]
    [DataRow("sky.png", false)]
    [DataRow("sky.webp", false)]
    [DataRow("sky.ktx2", false)]
    public void RadianceAndOpenExrImagesAreHdr(string name, bool expected)
        => _ = TextureImport.IsHdrImage(name).Should().Be(expected);

    // The leading bytes of a WebP file of each bitstream kind, a KTX2 file or an OpenEXR file, holding the size as
    // each stores it.
    private static byte[] Header(string kind, int width, int height)
    {
        if (kind == "panorama")
        {
            return OpenExrHeader(width, height);
        }

        var bytes = new byte[32];
        if (kind == "basis")
        {
            byte[] identifier = [0xAB, (byte)'K', (byte)'T', (byte)'X', (byte)' ', (byte)'2', (byte)'0', 0xBB, 0x0D, 0x0A, 0x1A, 0x0A];
            identifier.CopyTo(bytes, 0);
            BinaryPrimitives.WriteUInt32LittleEndian(bytes.AsSpan(20), (uint)width);
            BinaryPrimitives.WriteUInt32LittleEndian(bytes.AsSpan(24), (uint)height);
            return bytes;
        }

        "RIFF"u8.CopyTo(bytes);
        "WEBP"u8.CopyTo(bytes.AsSpan(8));
        switch (kind)
        {
            case "lossy":
                "VP8 "u8.CopyTo(bytes.AsSpan(12));
                BinaryPrimitives.WriteUInt16LittleEndian(bytes.AsSpan(26), (ushort)width);
                BinaryPrimitives.WriteUInt16LittleEndian(bytes.AsSpan(28), (ushort)height);
                break;
            case "lossless":
                "VP8L"u8.CopyTo(bytes.AsSpan(12));
                bytes[20] = 0x2F;
                BinaryPrimitives.WriteUInt32LittleEndian(bytes.AsSpan(21), (uint)(width - 1) | ((uint)(height - 1) << 14));
                break;
            default:
                "VP8X"u8.CopyTo(bytes.AsSpan(12));
                WriteUInt24(bytes, 24, width - 1);
                WriteUInt24(bytes, 27, height - 1);
                break;
        }

        return bytes;

        static void WriteUInt24(byte[] target, int offset, int value)
        {
            target[offset] = (byte)value;
            target[offset + 1] = (byte)(value >> 8);
            target[offset + 2] = (byte)(value >> 16);
        }
    }

    // An OpenEXR header with a "compression" attribute before a "dataWindow" whose origin is not zero.
    private static byte[] OpenExrHeader(int width, int height)
    {
        using var stream = new MemoryStream();
        using var writer = new BinaryWriter(stream, Encoding.ASCII);
        byte[] magicAndVersion = [0x76, 0x2F, 0x31, 0x01, 0x02, 0x00, 0x00, 0x00];
        writer.Write(magicAndVersion);
        writer.Write("compression\0compression\0"u8);
        writer.Write(1);
        writer.Write((byte)0);
        writer.Write("dataWindow\0box2i\0"u8);
        writer.Write(16);
        writer.Write(10);
        writer.Write(20);
        writer.Write(10 + width - 1);
        writer.Write(20 + height - 1);
        writer.Write((byte)0);
        writer.Flush();
        return stream.ToArray();
    }

    // A Radiance HDR header: the resolution line follows the blank line that ends the text header.
    private static string Radiance(int width, int height, string body)
        => string.Create(CultureInfo.InvariantCulture, $"#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y {height} +X {width}\n{body}");

    private static async Task<string?> RefusalOf(Func<Task> action)
    {
        try
        {
            await action().ConfigureAwait(false);
            return null;
        }
        catch (TextureImportException refusal)
        {
            return refusal.Code;
        }
    }

    private static string? RefusalOf(Func<TextureImportTarget> action)
    {
        try
        {
            _ = action();
            return null;
        }
        catch (TextureImportException refusal)
        {
            return refusal.Code;
        }
    }

    // A second project, its Content its own and a folder outside it mounted as RawMedia.
    private TestProject CreateProjectWithSharedMount()
    {
        const string root = @"C:\Shared\Game";
        _ = this.fileSystem.Directory.CreateDirectory(root);
        _ = this.fileSystem.Directory.CreateDirectory(SharedMedia);
        _ = TestProject.BindMounts(this.fileSystem, FileSystemPath.From(root), ("RawMedia", SharedMedia));
        return TestProject.Create(this.fileSystem, root, [new ProjectMount("Content", MountKind.Source, "Content"), new ProjectMount("RawMedia")]);
    }

    private TextureImportRequest Request(string image, string destination, string name)
        => new(this.project.Context, image, AssetPath.Parse(destination), name, "albedo", "srgb", "rgba8_srgb");

    private string WriteOutside(string name, byte[] content)
    {
        var path = Path.Combine(Outside, name);
        this.fileSystem.File.WriteAllBytes(path, content);
        return path;
    }

    private string WriteOutside(string name, string content) => this.WriteOutside(name, Encoding.ASCII.GetBytes(content));

    private JsonDocument ReadJson(string path)
        => JsonDocument.Parse(this.fileSystem.File.ReadAllBytes(this.project.PathOf(path).FullPath));
}
