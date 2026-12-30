// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Text;
using System.Text.Json;
using Json.Schema;
using Oxygen.Managed.Assets.Diagnostics;
using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Managed.Assets.Authoring;

/// <summary>What the readers of the engine's JSON descriptors share: parsing, the embedded engine schemas and problems.</summary>
internal static class DescriptorFormat
{
    private static readonly EngineSchemaSet Schemas = new(typeof(DescriptorFormat).Assembly);

    /// <summary>Parses descriptor JSON as the cooker does, with comments and trailing commas.</summary>
    /// <param name="jsonUtf8">The descriptor bytes, with or without a UTF-8 byte order mark.</param>
    /// <param name="notJsonCode">The code of the problem the family reports for bytes that are not JSON.</param>
    /// <param name="message">What is wrong, for the user.</param>
    /// <returns>The parsed document.</returns>
    /// <exception cref="AssetFormatException">The bytes are not JSON; the problem has the line and column of the error.</exception>
    public static JsonDocument Parse(ReadOnlySpan<byte> jsonUtf8, string notJsonCode, string message)
    {
        try
        {
            return JsonDocument.Parse(WithoutByteOrderMark(jsonUtf8).ToArray(), new JsonDocumentOptions
            {
                AllowTrailingCommas = true,
                CommentHandling = JsonCommentHandling.Skip,
            });
        }
        catch (JsonException exception)
        {
            var problem = new AssetProblem(DiagnosticSeverity.Error, notJsonCode, message)
            {
                Line = (int?)(exception.LineNumber + 1),
                Column = (int?)(exception.BytePositionInLine + 1),
                Explanation = exception.Message,
            };
            throw new AssetFormatException(problem, exception);
        }
    }

    /// <summary>Removes a UTF-8 byte order mark, which the cooker accepts.</summary>
    /// <param name="jsonUtf8">The descriptor bytes.</param>
    /// <returns>The bytes after the byte order mark, if any.</returns>
    public static ReadOnlySpan<byte> WithoutByteOrderMark(ReadOnlySpan<byte> jsonUtf8)
        => jsonUtf8.StartsWith(Encoding.UTF8.Preamble) ? jsonUtf8[Encoding.UTF8.Preamble.Length..] : jsonUtf8;

    /// <summary>Loads an engine schema embedded in this assembly, with the shared definitions it references.</summary>
    /// <param name="fileName">The schema's file name.</param>
    /// <returns>The schema.</returns>
    public static JsonSchema LoadSchema(string fileName) => Schemas.Get(fileName);

    /// <summary>Reads the text of an engine schema embedded in this assembly, for the lists it defines.</summary>
    /// <param name="fileName">The schema's file name.</param>
    /// <returns>The schema's JSON text.</returns>
    public static string ReadSchemaText(string fileName) => Schemas.ReadText(fileName);

    /// <summary>Checks a descriptor against its engine schema.</summary>
    /// <param name="schema">The schema.</param>
    /// <param name="descriptor">The descriptor.</param>
    /// <param name="code">The code of the problem the family reports for a descriptor its schema refuses.</param>
    /// <param name="message">What is wrong, for the user.</param>
    /// <exception cref="AssetFormatException">The schema refuses the descriptor; the explanation has each refused value,
    /// then what is around them.</exception>
    public static void Validate(JsonSchema schema, JsonElement descriptor, string code, string message)
    {
        var issues = SchemaIssue.Find(schema, descriptor);
        if (issues.Count > 0)
        {
            throw Problem(code, message, string.Join(Environment.NewLine, SchemaIssue.Lines(issues)));
        }
    }

    /// <summary>Creates the exception for an error problem.</summary>
    /// <param name="code">The problem's code.</param>
    /// <param name="message">What is wrong, for the user.</param>
    /// <param name="explanation">The technical detail, if any.</param>
    /// <returns>The exception to throw.</returns>
    public static AssetFormatException Problem(string code, string message, string? explanation = null)
        => new(new AssetProblem(DiagnosticSeverity.Error, code, message) { Explanation = explanation });
}
