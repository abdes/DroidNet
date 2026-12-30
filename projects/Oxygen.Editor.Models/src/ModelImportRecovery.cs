// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Text.Json;
using Oxygen.Managed.Core;

namespace Oxygen.Editor.Models;

/// <summary>What can still be read of a model import record that is not valid, and why the rest cannot.</summary>
/// <remarks>
/// Each part of the file is kept when the current schema accepts it and left out when it does not, so a record of which
/// one part is in an older format loses that part alone. Nothing is converted: the next import establishes again what an
/// import establishes, and a setting that is left out takes the importer's default. Without its source, its settings or
/// its source identity a record says nothing, and nothing of it is kept; neither is anything of a record that a newer
/// version of the editor wrote, which that version still reads.
/// </remarks>
/// <param name="Settings">The record with the parts that can be read, or <see langword="null"/> when too little can.</param>
/// <param name="Reason">Why the record is not valid, as a sentence that starts with <c>Its</c> or <c>It</c>.</param>
public sealed record ModelImportRecovery(ModelImportSettings? Settings, string Reason)
{
    private const string NodeContinuityKey = "node_continuity";
    private const string VersionKey = "schema_version";
    private const string SourceKey = "source";
    private const string SettingsKey = "settings";
    private const string SourceIdentityKey = "source_identity";
    private const string SurfaceProvenanceKey = "surface_provenance";
    private const string OlderFormat = "It is in an older format.";

    // The parts of a record it can do without, as the user knows them.
    private static readonly Dictionary<string, string> OptionalParts = new(StringComparer.Ordinal)
    {
        [SurfaceProvenanceKey] = "surface IDs",
        [NodeContinuityKey] = "node continuity",
        ["published_nodes"] = "imported nodes",
        ["new_nodes"] = "new nodes",
        ["vanished_nodes"] = "lost nodes",
        ["source_fingerprint"] = "list of source files",
    };

    /// <summary>Gets a value indicating whether everything the user chose can be read, the settings and the node continuity;
    /// what else is lost, the next import establishes again.</summary>
    public bool KeepsUserChoices { get; private init; }

    /// <summary>Reads what can be read of a record that is not valid.</summary>
    /// <param name="bytes">The record's bytes.</param>
    /// <param name="identity">The model's identity, which is where the record lives.</param>
    /// <returns>The parts that can be read, and why the others cannot.</returns>
    public static ModelImportRecovery From(ReadOnlyMemory<byte> bytes, AssetPath identity)
    {
        ArgumentNullException.ThrowIfNull(identity);
        try
        {
            using var document = JsonDocument.Parse(bytes);
            return document.RootElement.ValueKind == JsonValueKind.Object
                ? FromParts(PropertiesOf(document.RootElement), identity)
                : new(Settings: null, "It is not an import record.");
        }
        catch (JsonException)
        {
            return new(Settings: null, "Its file is damaged: it is not valid JSON.");
        }
    }

    /// <summary>Gets the bytes of a record that is not valid with its source rewritten, as relocating the model does;
    /// every other part stays as it is, also those that cannot be read.</summary>
    /// <param name="bytes">The record's bytes.</param>
    /// <param name="source">The source's new place, a file reference from the record.</param>
    /// <returns>The rewritten bytes.</returns>
    public static byte[] RewriteSource(ReadOnlyMemory<byte> bytes, string source)
    {
        using var document = JsonDocument.Parse(bytes);
        return ModelImportSettings.WriteFile(writer =>
        {
            foreach (var property in document.RootElement.EnumerateObject())
            {
                if (property.NameEquals(SourceKey))
                {
                    writer.WriteString(SourceKey, source);
                }
                else
                {
                    property.WriteTo(writer);
                }
            }
        });
    }

    private static ModelImportRecovery FromParts(Dictionary<string, JsonElement> written, AssetPath identity)
    {
        if (VersionOf(written.GetValueOrDefault(VersionKey)) > ModelImportSettings.CurrentSchemaVersion
            || ProvenanceVersionOf(written) > ModelImportSettings.SurfaceProvenanceVersion)
        {
            return new(Settings: null, "It was written by a newer version of the editor. Update the editor to read it.");
        }

        if (WhyNothingIsKept(written, identity) is { } missing)
        {
            return new(Settings: null, missing);
        }

        var settings = new Dictionary<string, JsonElement>(StringComparer.Ordinal);
        var kept = Minimum(written, settings);
        var lost = new List<string>();
        foreach (var (name, value) in PropertiesOf(written[SettingsKey]))
        {
            settings[name] = value;
            if (TryParse(kept, identity) is null)
            {
                _ = settings.Remove(name);
                lost.Add($"setting '{name}'");
            }
        }

        foreach (var (name, value) in written.Where(part => !kept.ContainsKey(part.Key)))
        {
            kept[name] = value;
            if (TryParse(kept, identity) is null)
            {
                _ = kept.Remove(name);
                lost.Add(OptionalParts.GetValueOrDefault(name, $"'{name}'"));
            }
        }

        var outdatedSurfaces = !kept.ContainsKey(SurfaceProvenanceKey) && ProvenanceVersionOf(written) < ModelImportSettings.SurfaceProvenanceVersion;
        return new(TryParse(kept, identity), lost.Count switch
        {
            0 => OlderFormat,
            1 when outdatedSurfaces => $"Its {lost[0]} are in an older format.",
            _ => $"Its {Enumerate(lost)} cannot be read.",
        })
        {
            KeepsUserChoices = settings.Count == PropertiesOf(written[SettingsKey]).Count && kept.ContainsKey(NodeContinuityKey) == written.ContainsKey(NodeContinuityKey),
        };
    }

    // A record without its source, settings or source identity names no model to import.
    private static string? WhyNothingIsKept(Dictionary<string, JsonElement> written, AssetPath identity)
    {
        if (!written.TryGetValue(SourceKey, out var source) || source.ValueKind != JsonValueKind.String)
        {
            return "It does not name its source.";
        }

        if (ModelImportSettings.WhyNotAReference(identity, source.GetString()!) is { } refusal)
        {
            return $"It names its source '{source.GetString()}': {refusal}";
        }

        if (!written.TryGetValue(SettingsKey, out var settings) || settings.ValueKind != JsonValueKind.Object)
        {
            return "It does not hold its settings.";
        }

        return written.ContainsKey(SourceIdentityKey) && TryParse(Minimum(written, []), identity) is not null
            ? null
            : "It does not hold the identity its node and surface IDs come from.";
    }

    // The parts every record has, in the current version, with the given settings.
    private static Dictionary<string, object> Minimum(Dictionary<string, JsonElement> written, Dictionary<string, JsonElement> settings)
        => new(StringComparer.Ordinal)
        {
            [VersionKey] = ModelImportSettings.CurrentSchemaVersion,
            [SourceKey] = written[SourceKey],
            [SettingsKey] = settings,
            [SourceIdentityKey] = written[SourceIdentityKey],
        };

    private static ModelImportSettings? TryParse(Dictionary<string, object> parts, AssetPath identity)
    {
        try
        {
            return ModelImportSettings.Parse(JsonSerializer.SerializeToUtf8Bytes(parts), identity);
        }
        catch (InvalidDataException)
        {
            return null;
        }
    }

    // A name the file repeats counts once, with its last value, as readers of the format take it.
    private static Dictionary<string, JsonElement> PropertiesOf(JsonElement element)
    {
        var properties = new Dictionary<string, JsonElement>(StringComparer.Ordinal);
        foreach (var property in element.EnumerateObject())
        {
            properties[property.Name] = property.Value;
        }

        return properties;
    }

    private static int? ProvenanceVersionOf(Dictionary<string, JsonElement> written)
        => written.TryGetValue(SurfaceProvenanceKey, out var provenance) && provenance.ValueKind == JsonValueKind.Object
            && provenance.TryGetProperty(VersionKey, out var version) ? VersionOf(version) : null;

    private static int? VersionOf(JsonElement value)
        => value.ValueKind == JsonValueKind.Number && value.TryGetInt32(out var version) ? version : null;

    private static string Enumerate(List<string> names)
        => names.Count == 1 ? names[0] : string.Join(", ", names.Take(names.Count - 1)) + " and " + names[^1];
}
