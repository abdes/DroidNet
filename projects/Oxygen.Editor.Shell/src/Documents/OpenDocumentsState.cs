// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using DroidNet.Aura;
using DroidNet.Aura.Windowing;
using Microsoft.UI;
using Oxygen.Editor.Data.Kept;
using Oxygen.Editor.Data.Settings;
using Oxygen.Editor.Documents;
using Oxygen.Managed.Core;
using Oxygen.Managed.Core.Diagnostics;

namespace Oxygen.Editor.Shell.Documents;

/// <summary>
/// The open documents of a project, which come back with it: the windows, the documents of each in the order of their tabs, and the
/// active one.
/// </summary>
/// <remarks>
/// They are kept from the moment they were opened again, so that a project that closes early loses nothing. A project that closes
/// closes its documents first; it keeps them as they were before.
/// </remarks>
public sealed class OpenDocumentsState : IDisposable
{
    /// <summary>The code of the diagnostic for a document that did not come back.</summary>
    public const string NotOpened = DiagnosticCodes.DocumentPrefix + "NOT_OPENED_AGAIN";

    /// <summary>The code of the diagnostic for open documents that could not be read.</summary>
    public const string NotRestored = DiagnosticCodes.DocumentPrefix + "OPEN_NOT_RESTORED";

    /// <summary>The code of the diagnostic for open documents that could not be written.</summary>
    public const string NotSaved = DiagnosticCodes.DocumentPrefix + "OPEN_NOT_SAVED";

    /// <summary>The identity of the record in the editor database.</summary>
    internal static readonly SettingKey<KeptDocuments> Key = new("Shell", "OpenDocuments");

    /// <summary>The payload version this editor reads and writes.</summary>
    internal const int CurrentVersion = 1;

    private readonly IDocumentTabs tabs;
    private readonly IWindowManagerService windows;
    private readonly IDocumentWindows documentWindows;
    private readonly IOperationResultPublisher operationResults;
    private readonly Guid projectId;
    private readonly KeptState<KeptDocuments> kept;

    private bool isFollowing;
    private bool isClosing;

    /// <summary>Initializes a new instance of the <see cref="OpenDocumentsState"/> class.</summary>
    /// <param name="tabs">The tabs of the project's windows.</param>
    /// <param name="windows">The windows, which know their positions.</param>
    /// <param name="documentWindows">Opens the windows of documents.</param>
    /// <param name="states">Keeps the open documents from one start to the next.</param>
    /// <param name="operationResults">Tells people what did not come back.</param>
    /// <param name="project">The settings of the project.</param>
    /// <param name="projectId">The identity of the project.</param>
    public OpenDocumentsState(
        IDocumentTabs tabs,
        IWindowManagerService windows,
        IDocumentWindows documentWindows,
        KeptStates states,
        IOperationResultPublisher operationResults,
        SettingContext project,
        Guid projectId)
    {
        ArgumentNullException.ThrowIfNull(tabs);
        ArgumentNullException.ThrowIfNull(states);
        this.tabs = tabs;
        this.windows = windows;
        this.documentWindows = documentWindows;
        this.operationResults = operationResults;
        this.projectId = projectId;
        this.kept = states.ForProject(
            Key,
            project,
            projectId,
            new KeptStateOptions<KeptDocuments>
            {
                IsUsable = IsUsable,
                Failed = this.OnNotKept,
            });

        tabs.DocumentOpened += this.OnTabsChanged;
        tabs.DocumentAttached += this.OnTabsChanged;
        tabs.DocumentActivated += this.OnTabsChanged;
        tabs.DocumentClosed += this.OnTabsChanged;
        tabs.TabMoved += this.OnTabsChanged;
    }

    /// <summary>Opens the documents that were open, where they were, and keeps the open ones from then on.</summary>
    /// <param name="workspace">The documents of the workspace window.</param>
    /// <returns><see langword="true"/> when a document came back.</returns>
    public async Task<bool> OpenAsync(IDocumentArea workspace)
    {
        ArgumentNullException.ThrowIfNull(workspace);
        var stored = await this.kept.LoadAsync().ConfigureAwait(true);
        var problems = new List<DocumentPlacement>();
        var isAnyOpen = false;
        foreach (var window in stored?.Windows ?? [])
        {
            isAnyOpen |= await this.OpenWindowAsync(workspace, window, problems).ConfigureAwait(true);
        }

        if (problems.Count != 0)
        {
            this.PublishNotOpened(problems);
        }

        this.isFollowing = true;
        if (stored is not null)
        {
            // What did not come back is told once.
            this.Keep();
        }

        return isAnyOpen;
    }

    /// <summary>Makes the close of the project keep the documents as they are now, before it closes them.</summary>
    /// <param name="close">The prepared close of the project's documents.</param>
    /// <returns>The same close, which keeps them once it is certain.</returns>
    public DocumentCloseTransaction KeepThrough(DocumentCloseTransaction close)
    {
        ArgumentNullException.ThrowIfNull(close);
        if (!this.isFollowing)
        {
            return close;
        }

        var open = this.Describe();
        return new DocumentCloseTransaction(
            () =>
            {
                this.isClosing = true;
                this.kept.Keep(open);
                return close.CommitAsync();
            },
            () =>
            {
                // A project that stays open after all goes on with its next document.
                this.isClosing = false;
                close.Dispose();
            });
    }

    /// <inheritdoc/>
    public void Dispose()
    {
        this.isFollowing = false;
        this.tabs.DocumentOpened -= this.OnTabsChanged;
        this.tabs.DocumentAttached -= this.OnTabsChanged;
        this.tabs.DocumentActivated -= this.OnTabsChanged;
        this.tabs.DocumentClosed -= this.OnTabsChanged;
        this.tabs.TabMoved -= this.OnTabsChanged;
    }

    private static string Explain(DocumentPlacement placement) => $"{placement.Asset.VirtualPath}: {placement.Problem}";

    private static bool IsUsable(KeptDocuments stored)
        => stored is { Version: CurrentVersion, Windows: not null }
            && stored.Windows.SelectMany(static window => window.Documents).All(static path => AssetPath.TryParse(path, out _));

    // Every document opens in the workspace, behind the active one. Those of another window then move there, as a tab does that
    // somebody tears out.
    private async Task<bool> OpenWindowAsync(IDocumentArea workspace, KeptWindow window, List<DocumentPlacement> problems)
    {
        var documents = new List<Document>();
        Document? active = null;
        foreach (var asset in window.Documents.Select(AssetPath.Parse))
        {
            var placement = await workspace.OpenBehindAsync(asset).ConfigureAwait(true);
            if (placement.Document is { } document)
            {
                documents.Add(document);
                active = string.Equals(window.Active, asset.VirtualPath, StringComparison.Ordinal) ? document : active;
            }
            else if (placement.Problem is not null)
            {
                problems.Add(placement);
            }
        }

        if (documents.Count == 0)
        {
            return false;
        }

        active ??= documents[^1];
        if (window.Placement is not { } position
            || await this.documentWindows.OpenAsync(position).ConfigureAwait(true) is not { } target)
        {
            return await workspace.ShowAsync(active).ConfigureAwait(true);
        }

        foreach (var document in documents)
        {
            if (this.tabs.FindWindow(document.Id) is { } source
                && await this.tabs.DetachDocumentAsync(source, document.Id).ConfigureAwait(true) is { } tab)
            {
                _ = await this.tabs.AttachDocumentAsync(target, tab, shouldSelect: false).ConfigureAwait(true);
            }
        }

        return await workspace.ShowAsync(active).ConfigureAwait(true);
    }

    private void OnTabsChanged(object? sender, EventArgs args)
    {
        if (this.isFollowing && !this.isClosing)
        {
            this.Keep();
        }
    }

    private void Keep() => this.kept.Keep(this.Describe());

    // The workspace comes first: it has the documents that move to the other windows.
    private KeptDocuments Describe()
        => new(
            this.projectId,
            CurrentVersion,
            [.. this.windows.OpenWindows
                .Select(this.DescribeWindow)
                .Where(static window => window.Documents.Count != 0)
                .OrderBy(static window => window.Placement is not null)]);

    private KeptWindow DescribeWindow(IManagedWindow window)
    {
        var shown = this.tabs.GetOpenDocuments(window.Id).OfType<DocumentTab>().ToList();
        var active = this.tabs.GetActiveDocumentId(window.Id);
        return new KeptWindow(
            shown.Count != 0 && window.Category == WindowCategory.Document ? this.windows.GetWindowPlacementString(window.Id) : null,
            [.. shown.Select(static tab => tab.Document.File.Asset.VirtualPath)],
            shown.Find(tab => tab.DocumentId == active)?.Document.File.Asset.VirtualPath);
    }

    private void PublishNotOpened(List<DocumentPlacement> problems)
        => this.Publish(
            problems.Count == 1 ? "A document was not opened again" : $"{problems.Count} documents were not opened again",
            string.Join(Environment.NewLine, problems.Select(Explain)),
            problems.Select(static placement => (NotOpened, Explain(placement), (Exception?)null)));

    private void OnNotKept(KeptStateFailure failure)
    {
        var (code, title, message) = failure.Problem is KeptStateProblem.NotSaved
            ? (NotSaved, "The open documents were not saved", "The next start opens those that were saved last.")
            : (NotRestored, "The open documents were not restored", "What was saved about them cannot be used. The project opens its default scene.");
        this.Publish(title, message, [(code, message, failure.Exception)]);
    }

    private void Publish(string title, string message, IEnumerable<(string Code, string Message, Exception? Cause)> causes)
    {
        var operationId = Guid.NewGuid();
        this.operationResults.Publish(new OperationResult
        {
            OperationId = operationId,
            OperationKind = WorkspaceOperationKinds.KeepDocuments,
            Status = OperationStatus.SucceededWithWarnings,
            Severity = DiagnosticSeverity.Warning,
            Title = title,
            Message = message,
            CompletedAt = DateTimeOffset.UtcNow,
            Diagnostics =
            [
                .. causes.Select(cause => new DiagnosticRecord
                {
                    OperationId = operationId,
                    Domain = FailureDomain.Document,
                    Severity = DiagnosticSeverity.Warning,
                    Code = cause.Code,
                    Message = cause.Message,
                    TechnicalMessage = cause.Cause?.Message,
                    ExceptionType = cause.Cause?.GetType().FullName,
                }),
            ],
        });
    }

    /// <summary>The open documents as they are kept.</summary>
    /// <param name="ProjectId">The project they belong to.</param>
    /// <param name="Version">The payload version.</param>
    /// <param name="Windows">The windows that have documents, the workspace first.</param>
    internal sealed record KeptDocuments(Guid ProjectId, int Version, IReadOnlyList<KeptWindow> Windows) : IProjectRecord;

    /// <summary>A window with documents.</summary>
    /// <param name="Placement">The position of a document window, or <see langword="null"/> for the workspace, which keeps its own.</param>
    /// <param name="Documents">The virtual paths of the documents, in the order of their tabs.</param>
    /// <param name="Active">The virtual path of the active one, if any.</param>
    internal sealed record KeptWindow(string? Placement, IReadOnlyList<string> Documents, string? Active);
}
