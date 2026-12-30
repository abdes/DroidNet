//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Data/MaterialDomain.h>
#include <Oxygen/Data/PakFormat_render.h>
#include <Oxygen/Data/ShaderReference.h>
#include <Oxygen/Data/Unorm16.h>
#include <Oxygen/Graphics/Common/Framebuffer.h>
#include <Oxygen/Graphics/Common/Types/ResourceStates.h>
#include <Oxygen/Scene/Camera/Perspective.h>
#include <Oxygen/Scene/Light/DirectionalLight.h>
#include <Oxygen/Scene/Light/SpotLight.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Scene/Types/SurfaceEffect.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Renderer.h>
#include <Oxygen/Vortex/RendererCapability.h>
#include <Oxygen/Vortex/Types/ViewPick.h>
#include <Oxygen/Vortex/test/Exposure/Fixtures/ExposureGpuFixture.h>
#include <Oxygen/Vortex/test/Exposure/Fixtures/ExposureLightingFixture.h>
#include <Oxygen/Vortex/test/Support/FirstSurface.h>

namespace oxygen::vortex::testing::exposure {

namespace {

  using data::MaterialDomain;
  using oxygen::vortex::testing::FirstSurfaceOf;
  using scene::SurfaceEffect;

  constexpr auto kExtent = 64U;
  constexpr auto kPixels = std::size_t { kExtent } * kExtent;
  constexpr auto kTolerance = 1.0e-3F;

  //! A camera looks down at a bot, with a floor far below it. Both are flat,
  //! face up, and fill the picture. Without a light, only what glows is seen.
  class ObjectEffectsGpuTest : public ExposureLightingGpuTest {
  protected:
    auto AdditionalCapabilities() const -> CapabilitySet override
    {
      return RendererCapabilityFamily::kShadowing;
    }

    auto SetUp() -> void override
    {
      ExposureLightingGpuTest::SetUp();
      view.viewport = {
        .width = static_cast<float>(kExtent),
        .height = static_cast<float>(kExtent),
      };
      ASSERT_TRUE(camera.GetCamera<scene::PerspectiveCamera>().SetViewport(
        view.viewport));
      const auto output = CreateRegisteredTexture({
        .width = kExtent,
        .height = kExtent,
        .format = Format::kRGBA32Float,
        .is_render_target = true,
        .initial_state = graphics::ResourceStates::kCommon,
      });
      framebuffer = Backend().CreateFramebuffer(
        graphics::FramebufferDesc {}.AddColorAttachment(output));

      floor_ = scene->CreateNode("Floor");
      floor_.GetRenderable().SetGeometry(
        mesh_node.GetRenderable().GetGeometry());
      ASSERT_TRUE(floor_.GetTransform().SetLocalPosition({ 0, 0, -10 }));
      ASSERT_TRUE(floor_.GetTransform().SetLocalScale({ 40, 40, 1 }));
      ASSERT_TRUE(Bot().GetTransform().SetLocalScale({ 20, 20, 1 }));
      expected_draws = 2U;
    }

    auto Bot() -> scene::SceneNode& { return mesh_node; }
    auto Floor() -> scene::SceneNode& { return floor_; }

    //! What both can wear.
    struct Paint {
      MaterialDomain domain { MaterialDomain::kOpaque };
      Vec3 color { 0.0F };
      Vec3 emission { 0.0F };
      float alpha { 1.0F };
      bool unlit { false };
    };
    auto Wear(scene::SceneNode& node, const Paint& paint) -> void
    {
      auto desc = data::pak::render::MaterialAssetDesc {};
      desc.material_domain = static_cast<std::uint8_t>(paint.domain);
      desc.flags = data::pak::render::kMaterialFlag_NoTextureSampling
        | data::pak::render::kMaterialFlag_DoubleSided
        | (paint.unlit ? data::pak::render::kMaterialFlag_Unlit : 0U);
      for (auto i = 0; i < 3; ++i) {
        desc.base_color[i] = paint.color[i];
        desc.emissive_factor[i] = paint.emission[i];
      }
      desc.base_color[3] = paint.alpha;
      desc.normal_scale = 1.0F;
      desc.roughness = data::Unorm16 { 1.0F };
      desc.ambient_occlusion = data::Unorm16 { 1.0F };
      ASSERT_TRUE(node.GetRenderable().SetMaterialOverride(FirstSurfaceOf(node),
        std::make_shared<data::MaterialAsset>(
          data::AssetKey::FromVirtualPath(
            "/test/ObjectEffects/" + std::to_string(++paints_) + ".omat"),
          desc, std::vector<data::ShaderReference> {})));
    }
    auto Lay(scene::SceneNode& node, const SurfaceEffect& effect) -> void
    {
      ASSERT_TRUE(node.GetRenderable().SetEffect(FirstSurfaceOf(node), effect));
    }

    //! The scene as it is lit, before exposure and grading.
    auto Picture(const bool forward) -> std::vector<Pixel>
    {
      RenderSurface(forward, 0.0F);
      if (HasFatalFailure() || probe->color == nullptr) {
        return {};
      }
      return ReadFloatTexture(*probe->color);
    }

    //! What the view shows in the end.
    auto Output() -> std::vector<Pixel>
    {
      RenderPublishedSurface(false);
      return ReadFloatTexture(
        *framebuffer->GetDescriptor().color_attachments.front().texture);
    }

    static auto Has(const Pixel& pixel, const Vec3& color,
      const float tolerance = kTolerance) -> bool
    {
      return std::abs(pixel.at(0) - color.x) <= tolerance
        && std::abs(pixel.at(1) - color.y) <= tolerance
        && std::abs(pixel.at(2) - color.z) <= tolerance;
    }
    static auto Count(const std::vector<Pixel>& pixels, const Vec3& color)
      -> std::size_t
    {
      return static_cast<std::size_t>(std::ranges::count_if(
        pixels, [&](const Pixel& pixel) -> bool { return Has(pixel, color); }));
    }

    //! Puts the camera between the bot and the floor. So it sees the floor and
    //! the shadow on it, and not what throws it.
    auto LookAtTheShadow() -> void
    {
      ASSERT_TRUE(Bot().GetTransform().SetLocalPosition({ 0, 0, 8 }));
      ASSERT_TRUE(Bot().GetTransform().SetLocalScale({ 40, 40, 1 }));
      ASSERT_TRUE(Floor().GetTransform().SetLocalPosition({ 0, 0, -3 }));
      Wear(Floor(), { .color = Vec3 { 1.0F } });
      Wear(Bot(), { .color = Vec3 { 1.0F } });
    }

    //! The light on the floor for each step in which the bot dissolves, the
    //! last one without it. All of the picture has to have the same.
    auto LightOnTheFloor() -> std::vector<float>
    {
      constexpr auto kSteps = 9U;
      auto light = std::vector<float> {};
      for (auto step = kSteps + 1U; step > 0U; --step) {
        const auto left = step - 1U;
        SCOPED_TRACE(left);
        Lay(Bot(),
          { .opacity = static_cast<float>(left) / static_cast<float>(kSteps) });
        const auto pixels = Picture(false);
        if (pixels.size() != kPixels) {
          ADD_FAILURE() << "there is no picture";
          return {};
        }
        const auto [least, most] = std::ranges::minmax(
          pixels, {}, [](const Pixel& pixel) -> float { return pixel.at(0); });
        light.push_back(most.at(0));
        EXPECT_NEAR(least.at(0), most.at(0), 2.0e-2F * most.at(0))
          << "the pattern is seen in the shadow";
      }
      return light;
    }

    //! Each step lets through as much light as the one before.
    static auto ExpectEvenSteps(const std::vector<float>& light) -> void
    {
      ASSERT_EQ(light.size(), 10U);
      const auto all = light.back();
      EXPECT_GT(all, 0.0F) << "the floor is lit without the bot";
      for (auto i = std::size_t { 0U }; i < light.size(); ++i) {
        EXPECT_NEAR(light.at(i) / all, static_cast<float>(i) / 9.0F, 2.0e-2F)
          << i << " of 9 texels are left out";
      }
    }

  private:
    scene::SceneNode floor_;
    unsigned paints_ { 0U };
  };

  //! A bot is hit. What it wears is on the floor too, which stays as it is.
  NOLINT_TEST_F(ObjectEffectsGpuTest, AGlowIsAddedToOneOfThem)
  {
    // Only a corner of the bot is in the picture.
    ASSERT_TRUE(Bot().GetTransform().SetLocalScale({ 1, 1, 1 }));
    ASSERT_TRUE(camera.GetTransform().SetLocalPosition({ 0, 0, 5 }));
    constexpr auto kPaint = Vec3 { 0.25F, 0.25F, 0.25F };
    constexpr auto kGlow = Vec3 { 2.0F, 1.0F, 0.0F };
    for (const auto domain :
      { MaterialDomain::kOpaque, MaterialDomain::kMasked }) {
      Wear(Bot(), { .domain = domain, .emission = kPaint });
      ASSERT_TRUE(
        Floor().GetRenderable().SetMaterialOverride(FirstSurfaceOf(Floor()),
          Bot().GetRenderable().ResolveSubmeshMaterial(
            data::LodIndex {}, data::SubmeshIndex {})));
      for (const auto forward : { false, true }) {
        SCOPED_TRACE(forward);
        Lay(Bot(), {});
        EXPECT_EQ(Count(Picture(forward), kPaint), kPixels);

        Lay(Bot(), { .glow = kGlow });
        const auto pixels = Picture(forward);
        const auto of_bot = Count(pixels, kPaint + kGlow);
        EXPECT_GT(of_bot, 0U);
        EXPECT_EQ(of_bot + Count(pixels, kPaint), kPixels);
      }
    }
  }

  //! What is not lit shows its color as it is, so the product can be read.
  NOLINT_TEST_F(ObjectEffectsGpuTest, ATintIsMultipliedWithTheColor)
  {
    Wear(Floor(), {});
    constexpr auto kColor = Vec3 { 0.5F, 1.0F, 0.25F };
    constexpr auto kTint = Vec3 { 1.0F, 0.5F, 0.5F };
    Wear(Bot(), { .color = kColor, .unlit = true });
    Lay(Bot(), { .tint = kTint });
    for (const auto forward : { false, true }) {
      SCOPED_TRACE(forward);
      EXPECT_EQ(Count(Picture(forward), kColor * kTint), kPixels);
    }
  }

  //! The pattern has 64 steps in 8 by 8 pixels, and the picture has only whole
  //! ones of it.
  NOLINT_TEST_F(ObjectEffectsGpuTest, WhatDissolvesLeavesOutPixels)
  {
    constexpr auto kBot = Vec3 { 1.0F, 0.0F, 0.0F };
    constexpr auto kFloor = Vec3 { 0.0F, 0.5F, 0.0F };
    Wear(Floor(), { .emission = kFloor });
    for (const auto domain :
      { MaterialDomain::kOpaque, MaterialDomain::kMasked }) {
      Wear(Bot(), { .domain = domain, .emission = kBot });
      for (const auto forward : { false, true }) {
        for (const auto part : { 64U, 48U, 32U, 16U, 1U, 0U }) {
          SCOPED_TRACE(forward);
          SCOPED_TRACE(part);
          Lay(Bot(), { .opacity = static_cast<float>(part) / 64.0F });
          const auto pixels = Picture(forward);
          EXPECT_EQ(Count(pixels, kBot), kPixels * part / 64U);
          EXPECT_EQ(Count(pixels, kFloor), kPixels * (64U - part) / 64U);
        }
      }
    }
  }

  //! Glass gets clearer everywhere, without a pattern.
  NOLINT_TEST_F(ObjectEffectsGpuTest, WhatIsTransparentGetsClearer)
  {
    Wear(Floor(), { .emission = { 0.0F, 1.0F, 0.0F } });
    Wear(Bot(),
      {
        .domain = MaterialDomain::kAlphaBlended,
        .emission = { 1.0F, 0.0F, 0.0F },
        .alpha = 0.5F,
      });
    Lay(Bot(), { .opacity = 0.5F });
    EXPECT_EQ(Count(Picture(false), Vec3 { 0.25F, 0.75F, 0.0F }), kPixels);
  }

  //! In nine steps, and evenly grey in each.
  NOLINT_TEST_F(ObjectEffectsGpuTest, AShadowOfTheSunDissolvesEvenly)
  {
    ASSERT_NO_FATAL_FAILURE(LookAtTheShadow());
    auto sun = scene->CreateNode("Sun");
    ASSERT_TRUE(sun.GetLight<scene::DirectionalLight>().Attach({
      .common = { .casts_shadows = true },
      .intensity_lux = 10.0F,
    }));
    // Straight down.
    ASSERT_TRUE(sun.GetTransform().SetLocalRotation(
      glm::quat { 0.70710678F, 0.70710678F, 0.0F, 0.0F }));
    ExpectEvenSteps(LightOnTheFloor());

    // Who hides can leave out the shadow.
    Lay(Bot(), { .opacity = 0.5F });
    ASSERT_TRUE(Bot().GetRenderable().SetCastsShadowsOverride(
      FirstSurfaceOf(Bot()), false));
    const auto without = Picture(false);
    Lay(Bot(), { .opacity = 0.0F });
    const auto nothing = Picture(false);
    ASSERT_EQ(without.size(), kPixels);
    ASSERT_EQ(nothing.size(), kPixels);
    EXPECT_NEAR(without.front().at(0), nothing.front().at(0),
      1.0e-3F * nothing.front().at(0));
  }

  //! The light falls off to the sides, so only the middle is looked at.
  NOLINT_TEST_F(ObjectEffectsGpuTest, AShadowOfASpotLightDissolvesEvenly)
  {
    ASSERT_NO_FATAL_FAILURE(LookAtTheShadow());
    // Far away, it is as bright everywhere in the picture.
    auto lamp = scene->CreateNode("Lamp");
    ASSERT_TRUE(lamp.GetLight<scene::SpotLight>().Attach({
      .common = { .casts_shadows = true },
      .range = 1000.0F,
      .luminous_flux_lm = 1.0e6F,
    }));
    ASSERT_TRUE(lamp.GetTransform().SetLocalPosition({ 0, 0, 200 }));
    ASSERT_TRUE(lamp.GetTransform().SetLocalRotation(
      glm::quat { 0.70710678F, 0.70710678F, 0.0F, 0.0F }));
    ExpectEvenSteps(LightOnTheFloor());
  }

  //! One color for each thing that is drawn over the picture, on black.
  constexpr auto kGreen = Vec3 { 0.0F, 1.0F, 0.0F };
  constexpr auto kRed = Vec3 { 1.0F, 0.0F, 0.0F };

  class HighlightGpuTest : public ObjectEffectsGpuTest {
  protected:
    auto SetUp() -> void override
    {
      ObjectEffectsGpuTest::SetUp();
      // The grid would be seen on the black.
      renderer_->SetGroundGridConfig({ .enabled = false });
      // All of the bot is in the picture, and a wall can stand before it.
      ASSERT_TRUE(camera.GetTransform().SetLocalPosition({ 0, 0, 10 }));
      ASSERT_TRUE(Bot().GetTransform().SetLocalScale({ 1, 1, 1 }));
      Wear(Bot(), {});
      Wear(Floor(), {});
      wall_ = scene->CreateNode("Wall");
      wall_.GetRenderable().SetGeometry(
        mesh_node.GetRenderable().GetGeometry());
      Wear(wall_, {});
      ASSERT_TRUE(wall_.GetTransform().SetLocalScale({ 20, 20, 1 }));
      ShowWall(false);
      // Until the meshes are there, nothing is drawn.
      ASSERT_NO_FATAL_FAILURE(RenderSurface(false, 0.0F));
    }

    //! In front of all of the bot, or not there.
    auto ShowWall(const bool shown) -> void
    {
      ASSERT_TRUE(wall_.GetTransform().SetLocalPosition({ 0, 0, 3 }));
      ASSERT_TRUE(
        wall_.GetFlags().SetLocalValue(scene::SceneNodeFlags::kVisible, shown));
      expected_draws = shown ? 3U : 2U;
    }
    auto Wall() -> scene::SceneNode& { return wall_; }

    //! How many pixels have some green, or some red. The black around them has
    //! only the noise of the tone mapper.
    struct Seen {
      std::size_t green { 0U };
      std::size_t red { 0U };
      float most_green { 0.0F };
      float most_red { 0.0F };
    };
    auto Look() -> Seen
    {
      constexpr auto kNoise = 1.0F / 255.0F;
      auto seen = Seen {};
      for (const auto& pixel : Output()) {
        seen.green += pixel.at(1) > kNoise ? 1U : 0U;
        seen.red += pixel.at(0) > kNoise ? 1U : 0U;
        seen.most_green = (std::max)(seen.most_green, pixel.at(1));
        seen.most_red = (std::max)(seen.most_red, pixel.at(0));
      }
      return seen;
    }

  private:
    scene::SceneNode wall_;
  };

  //! In the open, the line is seen and the silhouette is not. Behind the wall,
  //! it is the other way round, and the line is dimmed.
  NOLINT_TEST_F(HighlightGpuTest, ASilhouetteIsOnlySeenWhereItIsHidden)
  {
    const auto before = Look();
    EXPECT_EQ(before.green + before.red, 0U) << before.most_green;
    ASSERT_TRUE(Bot().GetHighlight().SetOutline(kGreen));
    ASSERT_TRUE(Bot().GetHighlight().SetSilhouette(kRed));
    const auto open = Look();
    EXPECT_GT(open.green, 0U);
    EXPECT_NEAR(open.most_green, 1.0F, 1.0e-2F);
    EXPECT_EQ(open.red, 0U);

    ASSERT_NO_FATAL_FAILURE(ShowWall(true));
    const auto hidden = Look();
    EXPECT_EQ(hidden.green, open.green);
    EXPECT_NEAR(hidden.most_green, 0.35F, 1.0e-2F);
    EXPECT_GT(hidden.red, open.green) << "all of its shape";
    EXPECT_NEAR(hidden.most_red, 0.6F, 1.0e-2F);

    ASSERT_TRUE(Bot().GetHighlight().Detach());
    const auto none = Look();
    EXPECT_EQ(none.green + none.red, 0U);
  }

  //! The back of a giant is hidden by his front. That is no reason to show it.
  NOLINT_TEST_F(HighlightGpuTest, WhatAThingHidesOfItselfIsNotSeen)
  {
    auto back = scene->CreateChildNode(Bot(), "Back");
    ASSERT_HAS_VALUE(back);
    back->GetRenderable().SetGeometry(Bot().GetRenderable().GetGeometry());
    Wear(*back, {});
    ASSERT_TRUE(back->GetTransform().SetLocalPosition({ 0, 0, -2 }));
    ASSERT_TRUE(Bot().GetHighlight().SetSilhouette(kRed));
    expected_draws = 3U;
    EXPECT_EQ(Look().red, 0U);

    ASSERT_NO_FATAL_FAILURE(ShowWall(true));
    expected_draws = 4U;
    EXPECT_GT(Look().red, 0U);
  }

  //! A giant walks behind the tower under the mouse.
  NOLINT_TEST_F(HighlightGpuTest, AGiantIsSeenThroughAnOutlinedTower)
  {
    ASSERT_NO_FATAL_FAILURE(ShowWall(true));
    ASSERT_TRUE(Bot().GetHighlight().SetSilhouette(kRed));
    const auto alone = Look();
    EXPECT_GT(alone.red, 0U);
    EXPECT_EQ(alone.green, 0U);

    // Smaller, so that its line is in the picture.
    ASSERT_TRUE(Wall().GetTransform().SetLocalScale({ 1.2F, 1.2F, 1.0F }));
    ASSERT_TRUE(Wall().GetHighlight().SetOutline(kGreen));
    const auto both = Look();
    EXPECT_GT(both.green, 0U);
    EXPECT_GT(both.red, 0U);
  }

  //! It keeps its whole shape for the line and for the mouse.
  NOLINT_TEST_F(HighlightGpuTest, WhatDissolvesIsOutlinedAndPickedAsAWhole)
  {
    ASSERT_TRUE(Bot().GetHighlight().SetOutline(kGreen));
    const auto whole = Look();
    ASSERT_GT(whole.green, 0U);
    for (const auto opacity : { 0.5F, 0.0F }) {
      SCOPED_TRACE(opacity);
      ASSERT_NO_FATAL_FAILURE(Lay(Bot(), { .opacity = opacity }));
      EXPECT_EQ(Look().green, whole.green);
    }

    auto picked = std::make_shared<ViewPickResult>();
    renderer_->RequestPublishedRuntimeViewPick(ViewId { surface_view_id },
      std::make_shared<ViewPickRequest>(
        ViewPickRect {
          .x = kExtent / 2U,
          .y = kExtent / 2U,
          .width = 1U,
          .height = 1U,
        },
        [picked](
          ViewPickResult result) -> void { *picked = std::move(result); }));
    constexpr auto kFrames = 4U;
    for (auto i = 0U;
      i < kFrames && picked->status != ViewPickResult::Status::kCompleted;
      ++i) {
      RenderPublishedSurface(false);
    }
    ASSERT_EQ(picked->hits.size(), 1U);
    EXPECT_EQ(picked->hits.front().node, Bot().GetHandle());
  }

} // namespace

} // namespace oxygen::vortex::testing::exposure
