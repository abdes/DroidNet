//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <memory>
#include <optional>

#include <Oxygen/Composition/Component.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scene/Detail/SettingsOwner.h>
#include <Oxygen/Scene/Detail/TransformComponent.h>
#include <Oxygen/Scene/Detail/WriteKey.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/api_export.h>

namespace oxygen::scene {

//! What is drawn over the finished picture for a node with all below it.
/*!
 A node without one of these belongs to the nearest one above it that has it.
 The colors are as they are seen in the picture, whatever its exposure.
*/
struct HighlightSettings {
  //! A line around it, dimmed where something else is in front.
  std::optional<Vec3> outline;
  //! The flat shape of what something else hides of it. Nothing is seen of it
  //! in the open.
  std::optional<Vec3> silhouette;

  auto operator==(const HighlightSettings&) const -> bool = default;
};

//! Why these settings are not valid; empty when they are.
OXGN_SCN_NDAPI auto ValidateSettings(const HighlightSettings& settings)
  -> std::optional<EditError>;

//! It is read here, and set through `SceneNode::GetHighlight()`.
class HighlightComponent final
  : public Component,
    public detail::SettingsOwner<HighlightSettings, detail::NotNoted> {
  OXYGEN_COMPONENT(HighlightComponent)
  OXYGEN_COMPONENT_REQUIRES(detail::TransformComponent)
  OXYGEN_COMPONENT_LISTED

public:
  explicit HighlightComponent(const HighlightSettings& settings)
    : SettingsOwner(settings)
  {
  }

  ~HighlightComponent() override = default;

  HighlightComponent(const HighlightComponent&) = default;
  HighlightComponent(HighlightComponent&&) = default;
  // To assign would go around the interface of the node.
  auto operator=(const HighlightComponent&) -> HighlightComponent& = delete;
  auto operator=(HighlightComponent&&) -> HighlightComponent& = delete;

  [[nodiscard]] auto IsCloneable() const noexcept -> bool override
  {
    return true;
  }
  [[nodiscard]] auto Clone() const -> std::unique_ptr<Component> override
  {
    return std::make_unique<HighlightComponent>(*this);
  }
};

} // namespace oxygen::scene
