// Distributed under the MIT License. See accompanying file LICENSE or copy
// at https://opensource.org/licenses/MIT.
// SPDX-License-Identifier: MIT

using Oxygen.Editor.Data.Settings;

namespace Oxygen.Editor.Shell.Layout;

/// <summary>What the application says about the layouts of a workspace window.</summary>
/// <param name="Settings">The settings of the project, in which the layouts are kept.</param>
/// <param name="ProjectId">The identity of the project.</param>
/// <param name="DocumentRoute">The route of the documents in the center of the window, as a URL has it.</param>
/// <param name="Presets">The first layout of each kind. The first of them is also for the kinds that have none.</param>
public sealed record WorkspaceLayoutContext(SettingContext Settings, Guid ProjectId, string DocumentRoute, IReadOnlyList<WorkspacePreset> Presets);
