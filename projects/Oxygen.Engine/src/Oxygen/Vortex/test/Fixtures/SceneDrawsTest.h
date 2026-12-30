
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <tuple>
#include <vector>

#include <glm/vec3.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/ResolvedView.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Data/MaterialDomain.h>
#include <Oxygen/Data/SurfaceId.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/SurfaceEffect.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/Resources/MaterialResidency.h>
#include <Oxygen/Vortex/ScenePrep/PreparedScene.h>
#include <Oxygen/Vortex/Types/DrawIndex.h>
#include <Oxygen/Vortex/Types/Generated.DrawContracts.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>
#include <Oxygen/Vortex/test/Fakes/GpuRows.h>
#include <Oxygen/Vortex/test/Fakes/TextureResidency.h>
#include <Oxygen/Vortex/test/Fixtures/GeometryResidencyTest.h>

namespace oxygen::vortex::testing {

//! A harbour with crates, that some views look at.
/*!
 After each frame that is drawn, it looks whether each view has the draws that
 the scene has now, found without anything that was kept from the frames before.
*/
class SceneDrawsTest : public GeometryResidencyTest {
protected:
  using Geometry = std::shared_ptr<const data::GeometryAsset>;
  using Material = std::shared_ptr<const data::MaterialAsset>;

  //! What tells one draw from another, without the row that it has.
  using DrawValues = std::tuple<std::uint32_t, std::uint32_t, std::uint32_t,
    std::int32_t, std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t,
    std::uint32_t, std::uint32_t, float, float, float, float, float, float>;

  struct Pane {
    ViewId view;
    glm::vec3 camera { 0.0F };
    glm::vec3 direction { 1.0F, 0.0F, 0.0F }; //!< In which it looks.
  };

  auto SetUp() -> void override;
  auto TearDown() -> void override;

  //! \param texture Of its color. None when it is zero.
  [[nodiscard]] static auto MakeMaterial(const std::string& name,
    data::MaterialDomain domain = data::MaterialDomain::kOpaque,
    bool two_sided = false, content::ResourceKey texture = {}) -> Material;

  //! Each LOD has one part for each material, in the same order.
  [[nodiscard]] static auto MakeGeometry(const std::string& name,
    const std::vector<Material>& materials, std::uint32_t lod_count = 1U)
    -> Geometry;

  //! \param lod_distance Where it goes from each LOD to the next one, in its
  //! radii, twice as far each time.
  auto AddCrate(const Geometry& geometry, const glm::vec3& place,
    float lod_distance = 10.0F) -> scene::SceneNode;

  //! The surface of a part, which is the same at all LODs.
  [[nodiscard]] static auto SurfaceOf(
    const Geometry& geometry, std::uint32_t part) -> data::SurfaceId;

  //! Starts the next frame, in which all that was sent has arrived.
  auto StartFrame() -> void;
  //! Updates the scene, and prepares it for these views. Checks the outcome
  //! when it could be sent.
  auto Draw(const std::vector<Pane>& panes) -> bool;
  auto DrawNextFrame(const std::vector<Pane>& panes) -> bool
  {
    StartFrame();
    return Draw(panes);
  }
  //! Draws until all meshes are there.
  auto DrawUntilReady(const std::vector<Pane>& panes) -> void;

  [[nodiscard]] auto ShapeOf(const scene::SceneNode& crate) const -> ShapeIndex
  {
    return prepared_->FindShape(crate.GetHandle());
  }
  [[nodiscard]] auto HasDraws(
    const scene::SceneNode& crate, const data::LodIndex lod) const -> bool
  {
    return !prepared_->DrawsOf(crate.GetHandle(), lod).empty();
  }
  //! All rows of a shape that are in a bin, at any LOD.
  [[nodiscard]] auto DrawsOf(const scene::SceneNode& crate) const
    -> std::set<DrawIndex>;
  //! As the GPU has it.
  [[nodiscard]] auto RowOf(DrawIndex draw) const -> DrawRow;
  //! What lies over the material of a draw, as the GPU has it.
  [[nodiscard]] auto EffectOf(DrawIndex draw) const -> scene::SurfaceEffect;
  //! Effects that the last frame wrote.
  [[nodiscard]] auto WrittenEffects() const -> std::uint32_t
  {
    return written_effects_;
  }
  //! Draws that the last frame wrote.
  [[nodiscard]] auto WrittenRows() const -> std::uint32_t
  {
    return written_rows_;
  }
  [[nodiscard]] auto CommandListCount() const -> std::size_t;

  [[nodiscard]] auto Prepared() const -> sceneprep::PreparedScene&
  {
    return *prepared_;
  }
  [[nodiscard]] auto Scene() const -> scene::Scene& { return *scene_; }
  [[nodiscard]] auto Materials() const -> const resources::MaterialResidency&
  {
    return *materials_;
  }
  [[nodiscard]] auto Textures() -> FakeTextureResidency& { return textures_; }

private:
  //! Of the rows, of the bins, and of the lists of all views.
  [[nodiscard]] auto UavsOfLists() const -> std::vector<ShaderVisibleIndex>;
  //! Does with the uploads what the shader does.
  auto WriteRows(const std::vector<ShaderVisibleIndex>& before) -> void;
  [[nodiscard]] auto ListOnGpu(const sceneprep::DrawListBuffer& list,
    std::size_t count) const -> std::vector<DrawIndex>;
  //! Those that the scene has now, at the LODs that the view shows.
  [[nodiscard]] auto DrawsOfScene(const Pane& pane)
    -> std::multiset<DrawValues>;
  [[nodiscard]] auto DrawsOfView(const Pane& pane) -> std::multiset<DrawValues>;
  auto CheckLists() -> void;

  FakeTextureResidency textures_;
  std::unique_ptr<RowWritePass> row_write_pass_;
  std::unique_ptr<resources::MaterialResidency> materials_;
  std::shared_ptr<scene::Scene> scene_;
  std::unique_ptr<sceneprep::PreparedScene> prepared_;
  GpuRows gpu_;
  std::set<ViewId> drawn_views_;
  std::uint32_t written_rows_ { 0U };
  std::uint32_t written_effects_ { 0U };
  std::uint32_t frame_ { 0U };
};

} // namespace oxygen::vortex::testing
