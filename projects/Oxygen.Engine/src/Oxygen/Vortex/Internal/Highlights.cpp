//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <optional>
#include <unordered_set>
#include <utility>
#include <vector>

#include <glm/vec4.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Graphics/Common/Types/Color.h>
#include <Oxygen/Scene/Detail/RenderableComponent.h>
#include <Oxygen/Scene/HighlightComponent.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNodeImpl.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Vortex/Internal/Highlights.h>
#include <Oxygen/Vortex/Types/ViewOutline.h>

namespace oxygen::vortex::internal {

namespace {

  using scene::HighlightComponent;
  using scene::HighlightSettings;
  using scene::NodeHandle;
  using scene::SceneNodeImpl;
  using scene::detail::RenderableComponent;

  //! What hides a shape is still seen through its silhouette.
  constexpr auto kSilhouetteAlpha = 0.6F;

  //! One of the two things that a node can have.
  using Which = std::optional<Vec3> HighlightSettings::*;

  auto ColorOf(const SceneNodeImpl& node, const Which which)
    -> std::optional<Vec3>
  {
    return node.HasComponent<HighlightComponent>()
      ? node.GetComponent<HighlightComponent>().GetSettings().*which
      : std::nullopt;
  }

  //! Calls \p visit for a node and all that belong to it: those below it, up to
  //! where one has a color of its own.
  template <typename Visit>
  auto ForEachOf(const scene::Scene& scene, const NodeHandle& root,
    const Which which, const Visit& visit) -> void
  {
    auto waiting = std::vector { root };
    while (!waiting.empty()) {
      const auto handle = waiting.back();
      waiting.pop_back();
      const auto& node = scene.GetNodeImplRef(handle);
      if (handle != root && ColorOf(node, which)) {
        continue;
      }
      if (node.HasComponent<RenderableComponent>()) {
        visit(handle);
      }
      for (auto child = node.AsGraphNode().GetFirstChild(); child.IsValid();
        child = scene.GetNodeImplRef(child).AsGraphNode().GetNextSibling()) {
        waiting.push_back(child);
      }
    }
  }

  auto ToVec4(const graphics::Color& color) -> glm::vec4
  {
    return { color.r, color.g, color.b, color.a };
  }

  class Collector {
  public:
    explicit Collector(const scene::Scene& scene)
      : scene_(&scene)
    {
    }

    //! \pre Each node only once.
    auto OutlineAll(
      const std::vector<NodeHandle>& nodes, const HighlightStyle& style) -> void
    {
      for (const auto& node : nodes) {
        if (outlined_.insert(node).second) {
          Add(node, style, found_.outlined);
        }
      }
    }

    //! Those that are outlined already stay as they are.
    auto AddOutlinesOfScene() -> void
    {
      const auto usual = ViewOutline {};
      const auto of_scene
        = FindAll(&HighlightSettings::outline, [&](const Vec3& color) {
            return HighlightStyle {
              .color = glm::vec4 { color, 1.0F },
              .radius = usual.radius,
              .hidden_alpha = usual.occluded_alpha,
            };
          });
      for (const auto& [node, style] : of_scene) {
        if (outlined_.insert(node).second) {
          Add(node, style, found_.outlined);
        }
      }
    }

    auto AddSilhouettesOfScene() -> void
    {
      const auto of_scene
        = FindAll(&HighlightSettings::silhouette, [](const Vec3& color) {
            return HighlightStyle {
              .color = glm::vec4 { color, 1.0F },
              .hidden_alpha = kSilhouetteAlpha,
            };
          });
      for (const auto& [node, style] : of_scene) {
        Add(node, style, found_.silhouetted);
      }
    }

    auto Take() -> Highlights { return std::move(found_); }

  private:
    struct Found {
      NodeHandle node;
      HighlightStyle style;
    };

    template <typename StyleFor>
    [[nodiscard]] auto FindAll(
      const Which which, const StyleFor& style_for) const -> std::vector<Found>
    {
      auto found = std::vector<Found> {};
      scene_->ForEachNodeWith<HighlightComponent>(
        [&](const NodeHandle& root, const SceneNodeImpl& /*node*/,
          const HighlightComponent& highlight) -> void {
          const auto& color = highlight.GetSettings().*which;
          if (!color) {
            return;
          }
          ForEachOf(*scene_, root, which, [&](const NodeHandle& node) -> void {
            found.push_back({ .node = node, .style = style_for(*color) });
          });
        });
      return found;
    }

    auto Add(const NodeHandle& node, const HighlightStyle& style,
      std::vector<HighlightedNode>& to) -> void
    {
      auto known = std::ranges::find(found_.styles, style);
      if (known == found_.styles.end()) {
        if (found_.styles.size() == Highlights::kMaxStyles) {
          ++found_.left_out;
          return;
        }
        known = found_.styles.insert(known, style);
      }
      to.push_back({
        .node = node,
        .style = static_cast<std::uint32_t>(
          std::distance(found_.styles.begin(), known)),
      });
    }

    observer_ptr<const scene::Scene> scene_;
    Highlights found_;
    std::unordered_set<NodeHandle> outlined_;
  };

} // namespace

auto CollectHighlights(const scene::Scene& scene,
  const observer_ptr<const ViewOutline> of_view) -> Highlights
{
  auto collector = Collector { scene };
  if (of_view != nullptr) {
    const auto style = [&](const graphics::Color& color) -> HighlightStyle {
      return {
        .color = ToVec4(color),
        .radius = of_view->radius,
        .hidden_alpha = of_view->occluded_alpha,
      };
    };
    // A node in both lists is active.
    collector.OutlineAll(of_view->active_nodes, style(of_view->active_color));
    collector.OutlineAll(of_view->nodes, style(of_view->color));
  }
  collector.AddOutlinesOfScene();
  collector.AddSilhouettesOfScene();
  return collector.Take();
}

} // namespace oxygen::vortex::internal
