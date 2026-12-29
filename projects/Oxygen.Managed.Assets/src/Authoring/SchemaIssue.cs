// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Text.Json;
using Json.Schema;

namespace Oxygen.Managed.Assets.Authoring;

/// <summary>One thing an engine schema refuses in a document, in the validator's words.</summary>
/// <remarks>
/// The validator reports every rule that did not hold. That includes the objects and lists around the refused value,
/// which are only wrong because of it, and rules that did not have to hold, such as the other alternatives of a value
/// that matches one. Here the refused value is the issue, what is around it is <paramref name="Around"/>, and rules
/// that did not have to hold are left out: they are no fault of the document.
/// </remarks>
/// <param name="Location">The JSON pointer of the refused value; empty for the document itself.</param>
/// <param name="Error">The rule it breaks and why.</param>
/// <param name="Around">What the validator says of everything around the value, from the document inwards.</param>
public sealed record SchemaIssue(string Location, string Error, IReadOnlyList<string> Around)
{
    private static readonly EvaluationOptions Options = new() { OutputFormat = OutputFormat.Hierarchical };

    /// <summary>Checks a document against a schema.</summary>
    /// <param name="schema">The schema.</param>
    /// <param name="document">The document.</param>
    /// <returns>What the schema refuses; empty when it accepts the document.</returns>
    public static IReadOnlyList<SchemaIssue> Find(JsonSchema schema, JsonElement document)
    {
        ArgumentNullException.ThrowIfNull(schema);
        var evaluation = schema.Evaluate(document, Options);
        return evaluation.IsValid ? [] : [.. In(evaluation, []).DistinctBy(static issue => (issue.Location, issue.Error))];
    }

    /// <summary>Gets the issue as one line.</summary>
    /// <returns>The location and the error.</returns>
    public override string ToString() => Line(this.Location, this.Error);

    /// <summary>Lists issues as lines: each refused value first, then what is around them, each line once.</summary>
    /// <param name="issues">The issues.</param>
    /// <returns>The lines.</returns>
    public static IReadOnlyList<string> Lines(IReadOnlyList<SchemaIssue> issues)
        => [.. issues.Select(static issue => issue.ToString()).Concat(issues.SelectMany(static issue => issue.Around)).Distinct(StringComparer.Ordinal)];

    private static string Line(string location, string error) => $"{(location.Length == 0 ? "The document" : location)}: {error}";

    // The result of a rule is an issue of its own unless results below it say more exactly what is refused.
    private static IEnumerable<SchemaIssue> In(EvaluationResults result, IReadOnlyList<string> around)
    {
        var location = result.InstanceLocation.ToString();
        var errors = result.Errors ?? new Dictionary<string, string>(StringComparer.Ordinal);
        var causes = (result.Details ?? [])
            .GroupBy(detail => KeywordOf(result, detail), StringComparer.Ordinal)
            .Where(static group => MustHold(group.Key, group))
            .ToDictionary(static group => group.Key, static group => group.Where(static detail => !detail.IsValid).ToArray(), StringComparer.Ordinal);
        foreach (var (keyword, error) in errors.Where(error => !causes.TryGetValue(error.Key, out var below) || below.Length == 0))
        {
            yield return new SchemaIssue(location, $"{keyword} {error}", around);
        }

        foreach (var (keyword, below) in causes)
        {
            var said = errors.TryGetValue(keyword, out var error) ? $"{keyword} {error}" : null;
            IReadOnlyList<string> outer = said is null ? around : [.. around, Line(location, said)];
            foreach (var issue in below.SelectMany(detail => IsForbidden(detail) && said is not null
                ? [new SchemaIssue(detail.InstanceLocation.ToString(), said, around)]
                : In(detail, outer)))
            {
                yield return issue;
            }
        }
    }

    // A value that may not be there at all fails against the schema `false`, which has nothing to say about it: the
    // rule that forbids it names it.
    private static bool IsForbidden(EvaluationResults detail) => detail.Errors is { Count: 1 } errors && errors.ContainsKey(string.Empty);

    // The outcome of `if` only selects a rule, and what is under `not` is expected to fail. Of alternatives, those that
    // do not match are no fault when another one does.
    private static bool MustHold(string keyword, IEnumerable<EvaluationResults> details) => keyword switch
    {
        "if" or "not" => false,
        "anyOf" or "oneOf" or "contains" => details.All(static detail => !detail.IsValid),
        _ => true,
    };

    private static string KeywordOf(EvaluationResults parent, EvaluationResults detail)
        => detail.EvaluationPath.ToString()[parent.EvaluationPath.ToString().Length..].Split('/', 3)[1];
}
