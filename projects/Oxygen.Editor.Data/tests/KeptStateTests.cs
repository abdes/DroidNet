// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Diagnostics.CodeAnalysis;
using AwesomeAssertions;
using Microsoft.Extensions.Time.Testing;
using Moq;
using Oxygen.Editor.Data.Kept;
using Oxygen.Editor.Data.Services;
using Oxygen.Editor.Data.Settings;

namespace Oxygen.Editor.Data.Tests;

/// <summary>What the editor keeps is read once, written after the last change, and never lost or thrown.</summary>
[TestClass]
[ExcludeFromCodeCoverage]
[TestCategory("Kept state")]
public sealed class KeptStateTests
{
    private const int CurrentVersion = 2;

    private static readonly SettingKey<Record> Key = new("Tests", "Record");
    private static readonly Guid Project = Guid.Parse("a1000000-0000-0000-0000-000000000001");

    private readonly Store store = new();
    private readonly FakeTimeProvider time = new();
    private readonly List<KeptStateProblem> problems = [];
    private readonly KeptStates sut;

    public KeptStateTests()
    {
        this.sut = new KeptStates(this.store.Manager, time: this.time);
    }

    [TestMethod]
    public async Task Keep_IsReadByTheNextOwner()
    {
        this.ForProject().Keep(new Record("a"));

        var next = await this.ForProject().LoadAsync().ConfigureAwait(false);

        _ = next.Should().Be(new Record("a"), "a load has the changes of others written first");
    }

    [TestMethod]
    public async Task Keep_SeveralTimes_WritesTheLastOneAfterTheyRest()
    {
        var state = this.ForProject();

        state.Keep(new Record("a"));
        state.Keep(new Record("b"));

        _ = this.store.Written.Should().BeEmpty();
        while (this.store.Written.Count == 0)
        {
            this.time.Advance(KeptStates.RestTime);
            await Task.Yield();
        }

        _ = this.store.Written.Should().Equal(new Record("b"));
    }

    [TestMethod]
    public async Task Keep_WhileAnotherIsWritten_IsWrittenAfterIt()
    {
        var state = this.ForProject();
        this.store.Saving = () => state.Keep(new Record("b"));
        state.Keep(new Record("a"));

        await state.FlushAsync().ConfigureAwait(false);

        _ = this.store.Written.Should().Equal(new Record("a"), new Record("b"));
    }

    [TestMethod]
    public async Task Flush_WritesWhatEveryOwnerHasLeft()
    {
        this.ForProject().Keep(new Record("a"));
        this.sut.ForUser(new SettingKey<Record>("Tests", "Other")).Keep(new Record("b"));

        await this.sut.FlushAsync().ConfigureAwait(false);

        _ = this.store.Written.Should().BeEquivalentTo([new Record("a"), new Record("b")]);
    }

    [TestMethod]
    [DataRow(CurrentVersion - 1)]
    [DataRow(CurrentVersion + 1)]
    public async Task Load_ARecordOfAnotherVersion_IsRefusedAndTold(int version)
    {
        this.store.Stored = new Record("a") { Version = version };

        var loaded = await this.ForProject().LoadAsync().ConfigureAwait(false);

        _ = loaded.Should().BeNull();
        _ = this.problems.Should().Equal(KeptStateProblem.Refused);
    }

    [TestMethod]
    public async Task Load_ARecordOfAnotherProject_IsIgnoredAndNotTold()
    {
        this.store.Stored = new Record("a") { ProjectId = Guid.NewGuid() };

        var loaded = await this.ForProject().LoadAsync().ConfigureAwait(false);

        _ = loaded.Should().BeNull();
        _ = this.problems.Should().BeEmpty();
    }

    [TestMethod]
    public async Task Load_WhenTheStoreFails_IsToldAndNotThrown()
    {
        this.store.Failure = new IOException("the disk is gone");

        var loaded = await this.ForProject().LoadAsync().ConfigureAwait(false);

        _ = loaded.Should().BeNull();
        _ = this.problems.Should().Equal(KeptStateProblem.Unreadable);
    }

    [TestMethod]
    public async Task Keep_WhenTheStoreFails_IsToldAndTheNextChangeIsWritten()
    {
        var state = this.ForProject();
        this.store.Failure = new IOException("the disk is full");
        state.Keep(new Record("a"));
        await state.FlushAsync().ConfigureAwait(false);
        _ = state.LastWriteFailed.Should().BeTrue();
        _ = this.problems.Should().Equal(KeptStateProblem.NotSaved);

        this.store.Failure = null;
        state.Keep(new Record("b"));
        await state.FlushAsync().ConfigureAwait(false);

        _ = state.LastWriteFailed.Should().BeFalse();
        _ = this.store.Stored.Should().Be(new Record("b"));
    }

    [TestMethod]
    public async Task Load_WithAChangeMadeMeanwhile_LeavesTheChange()
    {
        this.store.Stored = new Record("stored");
        this.store.Ready = new TaskCompletionSource();
        var state = this.ForProject();

        var loading = state.LoadAsync();
        state.Keep(new Record("changed"));
        this.store.Ready.SetResult();
        var loaded = await loading.ConfigureAwait(false);
        await state.FlushAsync().ConfigureAwait(false);

        _ = loaded.Should().BeNull("the change is newer than what is stored");
        _ = this.store.Written.Should().Equal(new Record("changed"));
    }

    [TestMethod]
    public async Task Load_WithAChangeMadeMeanwhile_WritesNothingBeforeBothAreOne()
    {
        this.store.Stored = new Record("stored");
        this.store.Ready = new TaskCompletionSource();
        var state = this.ForProject(merge: true);

        var loading = state.LoadAsync();
        state.Keep(new Record("changed"));
        var closing = this.sut.FlushAsync();
        _ = this.store.Written.Should().BeEmpty("the change alone would replace what is stored");
        this.store.Ready.SetResult();
        var loaded = await loading.ConfigureAwait(false);
        await closing.ConfigureAwait(false);

        _ = loaded.Should().Be(new Record("stored+changed"));
        _ = this.store.Written.Should().Equal(new Record("stored+changed"));
    }

    private KeptState<Record> ForProject(bool merge = false)
        => this.sut.ForProject(
            Key,
            SettingContext.Project("P"),
            Project,
            new KeptStateOptions<Record>
            {
                IsUsable = static record => record.Version == CurrentVersion,
                Merge = merge ? static (stored, change) => new Record(stored.Value + "+" + change.Value) : null,
                Failed = failure => this.problems.Add(failure.Problem),
            });

    private sealed record Record(string Value) : IProjectRecord
    {
        public Guid ProjectId { get; init; } = Project;

        public int Version { get; init; } = CurrentVersion;
    }

    // A store with one record, which can be slow and can fail. Several owners can write to it at once.
    private sealed class Store
    {
        private readonly Lock gate = new();

        public Store()
        {
            var manager = new Mock<IEditorSettingsManager>();
            _ = manager
                .Setup(value => value.LoadSettingAsync(It.IsAny<SettingKey<Record>>(), It.IsAny<SettingContext?>(), It.IsAny<IProgress<SettingsProgress>?>(), It.IsAny<CancellationToken>()))
                .Returns(async () =>
                {
                    await this.Ready.Task.ConfigureAwait(false);
                    return this.Failure is null ? this.Stored : throw this.Failure;
                });
            _ = manager
                .Setup(value => value.SaveSettingAsync(It.IsAny<SettingKey<Record>>(), It.IsAny<Record>(), It.IsAny<SettingContext?>(), It.IsAny<IProgress<SettingsProgress>?>(), It.IsAny<CancellationToken>()))
                .Returns((SettingKey<Record> _, Record value, SettingContext? _, IProgress<SettingsProgress>? _, CancellationToken _) => this.Failure is null ? this.Save(value) : Task.FromException(this.Failure));
            this.Manager = manager.Object;
            this.Ready.SetResult();
        }

        public IEditorSettingsManager Manager { get; }

        public Record? Stored { get; set; }

        public List<Record> Written { get; } = [];

        public Exception? Failure { get; set; }

        public TaskCompletionSource Ready { get; set; } = new();

        // Gets or sets what happens during the next write.
        public Action? Saving { get; set; }

        private Task Save(Record value)
        {
            lock (this.gate)
            {
                this.Stored = value;
                this.Written.Add(value);
            }

            var saving = this.Saving;
            this.Saving = null;
            saving?.Invoke();
            return Task.CompletedTask;
        }
    }
}
