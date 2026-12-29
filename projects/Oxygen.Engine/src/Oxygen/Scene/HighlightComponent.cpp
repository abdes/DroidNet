//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <optional>
#include <string>

#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scene/Detail/SceneNode_safecall_impl.h> // IWYU pragma: keep
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/HighlightComponent.h>
#include <Oxygen/Scene/Internal/SettingsRules.h>
#include <Oxygen/Scene/SceneNode.h>

namespace oxygen::scene {

auto ValidateSettings(const HighlightSettings& settings)
  -> std::optional<EditError>
{
  const auto check
    = [](const char* const field,
        const std::optional<Vec3>& color) -> std::optional<EditError> {
    if (!color
      || internal::SettingsRule { field, *color, internal::kUnit }.holds) {
      return std::nullopt;
    }
    return EditError {
      .field = std::string(field),
      .message = "each part must be from 0 to 1",
    };
  };
  auto problem = check("outline", settings.outline);
  return problem ? problem : check("silhouette", settings.silhouette);
}

auto SceneNode::GetHighlight() & noexcept -> Highlight
{
  return Highlight(*this);
}

auto SceneNode::GetHighlight() const& noexcept -> Highlight
{
  // NOLINTNEXTLINE(*-pro-type-const-cast)
  return Highlight(const_cast<SceneNode&>(*this));
}

auto SceneNode::Highlight::SetOutline(
  const std::optional<Vec3>& color, EditError* const error) noexcept -> bool
{
  auto settings = GetSettings().value_or(Settings {});
  settings.outline = color;
  return Put(settings, error);
}

auto SceneNode::Highlight::SetSilhouette(
  const std::optional<Vec3>& color, EditError* const error) noexcept -> bool
{
  auto settings = GetSettings().value_or(Settings {});
  settings.silhouette = color;
  return Put(settings, error);
}

//! The component is only there while it says something.
auto SceneNode::Highlight::Put(
  const Settings& settings, EditError* const error) noexcept -> bool
{
  if (settings != Settings {}) {
    return Replace(settings, error);
  }
  return Detach() || owner_->IsAlive();
}

} // namespace oxygen::scene
