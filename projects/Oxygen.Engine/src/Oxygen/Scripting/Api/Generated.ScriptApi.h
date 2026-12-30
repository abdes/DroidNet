//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from the headers of the script API. Do not edit.
// clang-format off

#pragma once

#include <array>
#include <span>

#include <Oxygen/Scripting/Bindings/Bridge/Members.h>
#include <Oxygen/Scripting/Bindings/Contracts/BindingDescription.h>

namespace oxygen::scripting::bindings {

auto DescribeCoreApp()
  -> std::span<const BindingNamespaceDescription>;
auto DescribeCoreConventions()
  -> std::span<const BindingNamespaceDescription>;
auto DescribeCoreEvents()
  -> std::span<const BindingNamespaceDescription>;
auto DescribeCoreHash()
  -> std::span<const BindingNamespaceDescription>;
auto DescribeCoreLog()
  -> std::span<const BindingNamespaceDescription>;
auto DescribeCoreMath()
  -> std::span<const BindingNamespaceDescription>;
auto DescribeCoreParam()
  -> std::span<const BindingNamespaceDescription>;
auto DescribeCoreReplay()
  -> std::span<const BindingNamespaceDescription>;
auto DescribeCoreScript()
  -> std::span<const BindingNamespaceDescription>;
auto DescribeCoreTime()
  -> std::span<const BindingNamespaceDescription>;
auto DescribeCoreUuid()
  -> std::span<const BindingNamespaceDescription>;
auto DescribeInputActions()
  -> std::span<const BindingNamespaceDescription>;
auto DescribeInputContexts()
  -> std::span<const BindingNamespaceDescription>;
auto DescribeInputMouse()
  -> std::span<const BindingNamespaceDescription>;
auto DescribeSceneAppearance()
  -> std::span<const BindingNamespaceDescription>;
auto DescribeSceneCameras()
  -> std::span<const BindingNamespaceDescription>;
auto DescribeSceneGame()
  -> std::span<const BindingNamespaceDescription>;
auto DescribeSceneLights()
  -> std::span<const BindingNamespaceDescription>;
auto DescribeSceneMessages()
  -> std::span<const BindingNamespaceDescription>;
auto DescribeSceneNodes()
  -> std::span<const BindingNamespaceDescription>;
auto DescribeSceneQueries()
  -> std::span<const BindingNamespaceDescription>;
auto DescribeSceneRays()
  -> std::span<const BindingNamespaceDescription>;
auto DescribeSceneScene()
  -> std::span<const BindingNamespaceDescription>;
auto DescribeSceneScripts()
  -> std::span<const BindingNamespaceDescription>;
auto DescribeSceneSurfaces()
  -> std::span<const BindingNamespaceDescription>;

//! What scripts get from the headers in the folder `Core`.
inline constexpr auto kCoreAreas = std::to_array<BindingNamespace>({
  { "app", bridge::RegisterArea<DescribeCoreApp>, DescribeCoreApp },
  { "conventions", bridge::RegisterArea<DescribeCoreConventions>, DescribeCoreConventions },
  { "events", bridge::RegisterArea<DescribeCoreEvents>, DescribeCoreEvents },
  { "hash", bridge::RegisterArea<DescribeCoreHash>, DescribeCoreHash },
  { "log", bridge::RegisterArea<DescribeCoreLog>, DescribeCoreLog },
  { "math", bridge::RegisterArea<DescribeCoreMath>, DescribeCoreMath },
  { "param", bridge::RegisterArea<DescribeCoreParam>, DescribeCoreParam },
  { "replay", bridge::RegisterArea<DescribeCoreReplay>, DescribeCoreReplay },
  { "script", bridge::RegisterArea<DescribeCoreScript>, DescribeCoreScript },
  { "time", bridge::RegisterArea<DescribeCoreTime>, DescribeCoreTime },
  { "uuid", bridge::RegisterArea<DescribeCoreUuid>, DescribeCoreUuid },
});

//! What scripts get from the headers in the folder `Input`.
inline constexpr auto kInputAreas = std::to_array<BindingNamespace>({
  { "actions", bridge::RegisterArea<DescribeInputActions>, DescribeInputActions },
  { "contexts", bridge::RegisterArea<DescribeInputContexts>, DescribeInputContexts },
  { "mouse", bridge::RegisterArea<DescribeInputMouse>, DescribeInputMouse },
});

//! What scripts get from the headers in the folder `Scene`.
inline constexpr auto kSceneAreas = std::to_array<BindingNamespace>({
  { "appearance", bridge::RegisterArea<DescribeSceneAppearance>, DescribeSceneAppearance },
  { "cameras", bridge::RegisterArea<DescribeSceneCameras>, DescribeSceneCameras },
  { "game", bridge::RegisterArea<DescribeSceneGame>, DescribeSceneGame },
  { "lights", bridge::RegisterArea<DescribeSceneLights>, DescribeSceneLights },
  { "messages", bridge::RegisterArea<DescribeSceneMessages>, DescribeSceneMessages },
  { "nodes", bridge::RegisterArea<DescribeSceneNodes>, DescribeSceneNodes },
  { "queries", bridge::RegisterArea<DescribeSceneQueries>, DescribeSceneQueries },
  { "rays", bridge::RegisterArea<DescribeSceneRays>, DescribeSceneRays },
  { "scene", bridge::RegisterArea<DescribeSceneScene>, DescribeSceneScene },
  { "scripts", bridge::RegisterArea<DescribeSceneScripts>, DescribeSceneScripts },
  { "surfaces", bridge::RegisterArea<DescribeSceneSurfaces>, DescribeSceneSurfaces },
});

} // namespace oxygen::scripting::bindings
