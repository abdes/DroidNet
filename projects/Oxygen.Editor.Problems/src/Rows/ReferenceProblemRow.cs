// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Globalization;
using Oxygen.Editor.ContentPipeline.Relocation;
using Oxygen.Editor.Controls.Feedback;
using Oxygen.Editor.Projects;
using Oxygen.Editor.Shell.Desktop;
using Oxygen.Managed.Assets.Diagnostics;

namespace Oxygen.Editor.Problems.Rows;

/// <summary>An asset that is missing, with every place that uses it: one pick repairs them all.</summary>
public sealed class ReferenceProblemRow : ProblemRow
{
    private const int NamedFiles = 3;

    private readonly IReadOnlyList<UnresolvedReferenceProblem> problems;

    /// <summary>Initializes a new instance of the <see cref="ReferenceProblemRow"/> class.</summary>
    /// <param name="problems">The problems of the references with the same text; at least one.</param>
    /// <param name="services">What repairs the references.</param>
    /// <param name="session">The project session.</param>
    /// <param name="outcome">Where a refusal is said.</param>
    /// <param name="desktop">The clipboard.</param>
    public ReferenceProblemRow(IReadOnlyList<UnresolvedReferenceProblem> problems, RetargetServices services, IProjectSession session, ProblemOutcome outcome, IDesktopIntegration desktop)
        : base(desktop)
    {
        ArgumentNullException.ThrowIfNull(problems);
        this.problems = problems;
        this.Retarget = new([.. problems.Select(static problem => problem.Reference)], services, session, outcome);
        this.Places = [.. problems.Select(problem => new ReferencePlace(problem.Reference, new([problem.Reference], services, session, outcome)))];
    }

    /// <inheritdoc/>
    public override IReadOnlyList<AssetProblem> Problems => this.problems;

    /// <summary>Gets what gives every place another asset.</summary>
    public ReferenceRetarget Retarget { get; }

    /// <summary>Gets the places that use the asset.</summary>
    public IReadOnlyList<ReferencePlace> Places { get; }

    /// <inheritdoc/>
    public override string Message => this.problems.Count == 1
        ? this.problems[0].Message
        : string.Create(CultureInfo.CurrentCulture, $"{this.problems.Count} places use {this.problems[0].Name}, {this.problems[0].Reason}");

    /// <inheritdoc/>
    public override string Caption => this.Places.Count == 1
        ? this.Places[0].Reference.Owner ?? string.Empty
        : FindingItems.Summarize([.. this.Places.Select(static place => place.AssetName).Distinct(StringComparer.Ordinal)], NamedFiles);

    /// <inheritdoc/>
    public override object? Details => this.Places.Count > 1 ? this : null;
}
