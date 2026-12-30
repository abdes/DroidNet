// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Text.Json.Nodes;

namespace Oxygen.Editor.Runtime.RemoteControl;

/// <summary>Reads the values of an engine's answers; what is missing reads as nothing.</summary>
internal static class EngineAnswerReading
{
    extension(JsonNode? node)
    {
        /// <summary>Gets a value as one types it: a text without its quotes, a number and an on or off as they are.</summary>
        /// <returns>The text; empty when there is no value.</returns>
        public string Text() => node switch
        {
            null => string.Empty,
            JsonValue value when value.TryGetValue<string>(out var text) => text,
            _ => node.ToJsonString(),
        };

        /// <summary>Gets a number.</summary>
        /// <returns>The number, or <see langword="null"/> when the value is none.</returns>
        public double? Number() => node is JsonValue value && value.TryGetValue<double>(out var number) ? number : null;

        /// <summary>Gets the items of a list.</summary>
        /// <returns>The items; none when the value is no list.</returns>
        public IEnumerable<JsonNode?> Items() => node as JsonArray ?? [];
    }
}
