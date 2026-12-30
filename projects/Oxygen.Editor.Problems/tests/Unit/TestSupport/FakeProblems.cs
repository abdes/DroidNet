// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Managed.Assets.Diagnostics;

namespace Oxygen.Editor.Problems.Unit.Tests.TestSupport;

/// <summary>A problem source whose problems a test sets.</summary>
internal sealed class FakeProblems : IAssetProblemSource
{
    public event EventHandler? ProblemsChanged;

    public IReadOnlyList<AssetProblem> Problems { get; private set; } = [];

    public void Set(params AssetProblem[] problems)
    {
        this.Problems = problems;
        this.ProblemsChanged?.Invoke(this, EventArgs.Empty);
    }
}
