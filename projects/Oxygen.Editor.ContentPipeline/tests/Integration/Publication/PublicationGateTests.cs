// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using System.Collections.Concurrent;
using System.Runtime.ExceptionServices;
using AwesomeAssertions;
using Oxygen.Editor.ContentPipeline.Publication;
using Oxygen.Editor.ContentPipeline.TestSupport;
using Oxygen.Managed.Core;

namespace Oxygen.Editor.ContentPipeline.Integration.Tests.Publication;

[TestClass]
internal sealed class PublicationGateTests
{
    // ERROR_SHARING_VIOLATION and ERROR_LOCK_VIOLATION, as the HRESULT of the IOException a contended open raises.
    private const int SharingViolation = unchecked((int)0x80070020);
    private const int LockViolation = unchecked((int)0x80070021);

    public TestContext TestContext { get; set; } = null!;

    [TestMethod]
    [DoNotParallelize]
    public async Task SelectionGateContentionDoesNotRaiseFirstChanceExceptions()
    {
        using var project = new ProjectDirectory();
        using var cancellation = CancellationTokenSource.CreateLinkedTokenSource(this.TestContext.CancellationToken);
        cancellation.CancelAfter(TimeSpan.FromSeconds(5));
        using var held = await CookOutputLease.AcquireWriteAsync(FileSystemPath.From(project.Root), cancellation.Token).ConfigureAwait(false);
        var exceptions = new ConcurrentQueue<Exception>();

        // The gate contends on a file lock: a busy refusal or a sharing or lock violation is what contention would
        // raise. The observer sees the whole process, whose other threads (a TLS socket of the test host) raise
        // their own I/O errors.
        void Observe(object? sender, FirstChanceExceptionEventArgs args)
        {
            if (args.Exception is CookOutputBusyException or IOException { HResult: SharingViolation or LockViolation })
            {
                exceptions.Enqueue(args.Exception);
            }
        }

        AppDomain.CurrentDomain.FirstChanceException += Observe;
        try
        {
            var pending = CookOutputLease.AcquireWriteAsync(FileSystemPath.From(project.Root), cancellation.Token);
            await Task.Delay(120, cancellation.Token).ConfigureAwait(false);
            _ = pending.IsCompleted.Should().BeFalse();
            held.Dispose();
            using var acquired = await pending.WaitAsync(cancellation.Token).ConfigureAwait(false);
            _ = exceptions.Should().BeEmpty();
        }
        finally
        {
            AppDomain.CurrentDomain.FirstChanceException -= Observe;
        }
    }
}
