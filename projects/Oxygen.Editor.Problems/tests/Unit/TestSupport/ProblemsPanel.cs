// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.TimeMachine;
using Moq;
using Oxygen.Editor.Assets;
using Oxygen.Editor.ContentPipeline;
using Oxygen.Editor.ContentPipeline.Relocation;
using Oxygen.Editor.Data.Kept;
using Oxygen.Editor.Data.Testing;
using Oxygen.Editor.Models;
using Oxygen.Editor.Problems.Rows;
using Oxygen.Editor.Projects.Testing;
using Oxygen.Editor.Shell.Desktop;
using Oxygen.Editor.Shell.Documents;
using Oxygen.Editor.Shell.Windows;
using Oxygen.Managed.Assets.Diagnostics;
using Testably.Abstractions.Testing;

namespace Oxygen.Editor.Problems.Unit.Tests.TestSupport;

/// <summary>The Problems panel's view model over fakes of every port its rows use, in a project without files.</summary>
internal sealed class ProblemsPanel : IDisposable
{
    private readonly List<IAssetProblemSource> sources = [];
    private ProblemsViewModel? model;

    /// <summary>Gets the settings that the panel keeps its filters in; another panel over the same ones is the next start.</summary>
    public InMemoryEditorSettings Settings { get; init; } = new();

    public KeptStates States => field ??= new(this.Settings);

    public TestProject Project { get; } = TestProject.Create(new MockFileSystem());

    public TestSession Session => field ??= new(this.Project.Context);

    public FakeRuntimeProblems Runtime { get; } = new();

    public Mock<ICodeEditorService> CodeEditor { get; } = new();

    public Mock<ICookIssueReveal> CookIssues { get; } = new();

    public Mock<IContentPipelineService> Pipeline { get; } = new();

    public Mock<IModelImportPrompt> Prompt { get; } = new();

    public Mock<IAssetReveal> AssetReveal { get; } = new();

    public Mock<IAssetRelocationService> Relocation { get; } = new();

    public Mock<IAssetFeed> Assets { get; } = new();

    public Mock<IHistoryService> Histories { get; } = new();

    public Mock<IDocumentArea> Documents { get; } = new();

    public Mock<IDesktopIntegration> Desktop { get; } = new();

    /// <summary>Gets the view model, created over the sources followed so far.</summary>
    public ProblemsViewModel Model => this.model ??= this.CreateModel();

    /// <summary>Adds a source the panel follows.</summary>
    /// <param name="source">The source.</param>
    /// <returns>This panel.</returns>
    public ProblemsPanel Follow(params IAssetProblemSource[] source)
    {
        this.sources.AddRange(source);
        return this;
    }

    /// <summary>Adds a source with the given problems.</summary>
    /// <param name="problems">The problems.</param>
    /// <returns>The source, whose problems a test can change.</returns>
    public FakeProblems Report(params AssetProblem[] problems)
    {
        var source = new FakeProblems();
        source.Set(problems);
        this.sources.Add(source);
        return source;
    }

    /// <summary>Gets the one row of a type.</summary>
    /// <typeparam name="T">The row's type.</typeparam>
    /// <returns>The row.</returns>
    public T Row<T>()
        where T : ProblemRow
        => this.Model.Rows.OfType<T>().Single();

    public void Dispose()
    {
        this.model?.Dispose();
        this.Session.Dispose();
    }

    private ProblemsViewModel CreateModel()
    {
        var outcome = new ProblemOutcome();
        var factory = new ProblemRowFactory(
            this.Session,
            this.CodeEditor.Object,
            this.Runtime,
            this.Runtime,
            this.CookIssues.Object,
            new(this.Relocation.Object, this.Assets.Object, this.Histories.Object, this.Documents.Object),
            new(this.Session, this.Pipeline.Object, this.Prompt.Object, this.AssetReveal.Object),
            outcome,
            this.Desktop.Object);
        return new(new AssetProblemSources(this.sources), new(factory), outcome, this.Session, this.States);
    }
}
