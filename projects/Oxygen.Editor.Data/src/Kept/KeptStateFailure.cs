// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

namespace Oxygen.Editor.Data.Kept;

/// <summary>A failure to read or to write a kept record.</summary>
/// <param name="Problem">What went wrong.</param>
/// <param name="Exception">The reason.</param>
public sealed record KeptStateFailure(KeptStateProblem Problem, Exception Exception);
