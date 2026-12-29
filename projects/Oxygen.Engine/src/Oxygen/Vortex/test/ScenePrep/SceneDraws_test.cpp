
#include <set>

#include <glm/vec3.hpp>

#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Data/MaterialDomain.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Types/ChangedShapes.h>
#include <Oxygen/Vortex/Types/PassMask.h>
#include <Oxygen/Vortex/test/Fixtures/SceneDrawsTest.h>

namespace oxygen::vortex::testing {
namespace {

  using data::LodIndex;
  using data::MaterialDomain;
  using ::testing::Contains;
  using ::testing::ElementsAre;
  using ::testing::Field;
  using ::testing::IsEmpty;
  using ::testing::SizeIs;

  constexpr auto kPane = ViewId { 1U };
  constexpr auto kOtherPane = ViewId { 2U };
  constexpr auto kHere = glm::vec3 { 0.0F };

  NOLINT_TEST_F(SceneDrawsTest, WhenOnlyTheCameraMovesNothingIsSent)
  {
    const auto geometry
      = MakeGeometry("crate", { MakeMaterial("wood"), MakeMaterial("iron") });
    const auto crate = AddCrate(geometry, kHere);
    DrawUntilReady({ { .view = kPane } });
    EXPECT_THAT(DrawsOf(crate), SizeIs(2U));
    const auto made = Prepared().GetDrawStats().added;

    for (const auto x : { 1.0F, 5.0F, -30.0F }) {
      ASSERT_TRUE(
        DrawNextFrame({ { .view = kPane, .camera = { x, 0.0F, 0.0F } } }));
      EXPECT_EQ(CommandListCount(), 0U);
      EXPECT_EQ(WrittenRows(), 0U);
      EXPECT_THAT(Prepared().Changed().All(), IsEmpty());
    }
    EXPECT_EQ(Prepared().GetDrawStats().added, made);
  }

  NOLINT_TEST_F(SceneDrawsTest, ShapeThatMovesKeepsItsDraws)
  {
    auto crate
      = AddCrate(MakeGeometry("crate", { MakeMaterial("wood") }), kHere);
    DrawUntilReady({ { .view = kPane } });
    const auto draws = DrawsOf(crate);

    crate.GetTransform().SetLocalPosition({ 3.0F, 0.0F, 0.0F });
    ASSERT_TRUE(DrawNextFrame({ { .view = kPane } }));
    EXPECT_EQ(WrittenRows(), 0U);
    EXPECT_EQ(DrawsOf(crate), draws);
  }

  //! Two windows on one scene. What both show is there once.
  NOLINT_TEST_F(SceneDrawsTest, ViewsShareTheDrawsOfALod)
  {
    const auto crate
      = AddCrate(MakeGeometry("crate", { MakeMaterial("wood") }, 2U), kHere);
    const auto near = Pane { .view = kPane };
    const auto far
      = Pane { .view = kOtherPane, .camera = { 500.0F, 0.0F, 0.0F } };

    DrawUntilReady({ near, { .view = kOtherPane } });
    EXPECT_THAT(DrawsOf(crate), SizeIs(1U));

    DrawUntilReady({ near, far });
    EXPECT_THAT(DrawsOf(crate), SizeIs(2U));
    const auto made = Prepared().GetDrawStats().added;
    ASSERT_TRUE(DrawNextFrame({ far, near }));
    EXPECT_EQ(Prepared().GetDrawStats().added, made);
  }

  NOLINT_TEST_F(SceneDrawsTest, OnlyLodsThatAreShownAreMade)
  {
    const auto geometry = MakeGeometry("crate", { MakeMaterial("wood") }, 3U);
    const auto crate = AddCrate(geometry, kHere);
    const auto far = Pane { .view = kPane, .camera = { 900.0F, 0.0F, 0.0F } };
    DrawUntilReady({ far });
    ASSERT_THAT(DrawsOf(crate), SizeIs(1U));
    EXPECT_EQ(RowOf(*DrawsOf(crate).begin()).lod, 2U);
    EXPECT_EQ(Residency().GetStats().added, 1U);

    // The crate is in the picture in each frame on the way.
    constexpr auto kFrames = 4U;
    for (auto i = 0U; i < kFrames; ++i) {
      ASSERT_TRUE(DrawNextFrame({ { .view = kPane } }));
      const auto lod = Prepared().View(kPane).lods.At(ShapeOf(crate));
      EXPECT_TRUE(HasDraws(crate, lod));
    }
    EXPECT_TRUE(HasDraws(crate, LodIndex { 0U }));
    EXPECT_EQ(Residency().GetStats().added, 2U);
  }

  //! The camera flies away. The crate is in the picture all the time.
  NOLINT_TEST_F(SceneDrawsTest, LastLodIsShownUntilTheNextOneIsThere)
  {
    const auto crate
      = AddCrate(MakeGeometry("crate", { MakeMaterial("wood") }, 2U), kHere);
    const auto near = Pane { .view = kPane };
    const auto far = Pane { .view = kPane, .camera = { 500.0F, 0.0F, 0.0F } };
    const auto shown = [&] -> LodIndex {
      return Prepared().View(kPane).lods.At(ShapeOf(crate));
    };
    DrawUntilReady({ near });
    EXPECT_EQ(shown(), LodIndex { 0U });

    ASSERT_TRUE(DrawNextFrame({ far }));
    EXPECT_EQ(shown(), LodIndex { 0U });
    EXPECT_EQ(Residency().GetStats().added, 2U) << "it is asked for";
    ASSERT_TRUE(DrawNextFrame({ far }));
    EXPECT_EQ(shown(), LodIndex { 1U });

    ASSERT_TRUE(DrawNextFrame({ near }));
    EXPECT_EQ(shown(), LodIndex { 0U });
    EXPECT_EQ(Residency().GetStats().added, 2U);
  }

  //! So that its textures load while the mesh is on its way.
  NOLINT_TEST_F(SceneDrawsTest, MaterialsAreAskedForTogetherWithTheMesh)
  {
    const auto crate = AddCrate(
      MakeGeometry("crate", { MakeMaterial("wood"), MakeMaterial("iron") }),
      kHere);
    ASSERT_TRUE(DrawNextFrame({ { .view = kPane } }));
    EXPECT_THAT(DrawsOf(crate), SizeIs(0U));
    EXPECT_EQ(Materials().GetStats().added, 2U);
  }

  NOLINT_TEST_F(SceneDrawsTest, HiddenShapeLeavesItsBinsAndKeepsItsRows)
  {
    auto crate = AddCrate(
      MakeGeometry("crate", { MakeMaterial("wood"), MakeMaterial("iron") }),
      kHere);
    DrawUntilReady({ { .view = kPane } });
    const auto draws = DrawsOf(crate);
    const auto stats = Prepared().GetDrawStats();

    ASSERT_TRUE(
      crate.GetFlags().SetLocalValue(scene::SceneNodeFlags::kVisible, false));
    ASSERT_TRUE(DrawNextFrame({ { .view = kPane } }));
    EXPECT_THAT(DrawsOf(crate), IsEmpty());
    EXPECT_EQ(WrittenRows(), 0U);
    EXPECT_EQ(Prepared().GetDrawStats().ready, stats.ready);

    ASSERT_TRUE(
      crate.GetFlags().SetLocalValue(scene::SceneNodeFlags::kVisible, true));
    ASSERT_TRUE(DrawNextFrame({ { .view = kPane } }));
    EXPECT_EQ(DrawsOf(crate), draws);
    EXPECT_EQ(Prepared().GetDrawStats().added, stats.added);
  }

  //! A part that is painted keeps its row, also when it needs another pipeline.
  NOLINT_TEST_F(SceneDrawsTest, PaintedPartKeepsItsRow)
  {
    const auto geometry
      = MakeGeometry("crate", { MakeMaterial("wood"), MakeMaterial("iron") });
    auto crate = AddCrate(geometry, kHere);
    DrawUntilReady({ { .view = kPane } });
    const auto draws = DrawsOf(crate);

    for (const auto domain : {
           MaterialDomain::kMasked,
           MaterialDomain::kAlphaBlended,
           MaterialDomain::kOpaque,
         }) {
      ASSERT_TRUE(crate.GetRenderable().SetMaterialOverride(
        SurfaceOf(geometry, 1U), MakeMaterial("paint", domain, true)));
      ASSERT_TRUE(DrawNextFrame({ { .view = kPane } }));
      EXPECT_EQ(DrawsOf(crate), draws);
    }

    ASSERT_TRUE(crate.GetRenderable().SetVisibilityOverride(
      SurfaceOf(geometry, 0U), false));
    ASSERT_TRUE(DrawNextFrame({ { .view = kPane } }));
    EXPECT_THAT(DrawsOf(crate), SizeIs(1U));
    EXPECT_THAT(draws, Contains(*DrawsOf(crate).begin()));
  }

  NOLINT_TEST_F(SceneDrawsTest, MirrorImageNeedsAnotherPipeline)
  {
    auto crate
      = AddCrate(MakeGeometry("crate", { MakeMaterial("wood") }), kHere);
    DrawUntilReady({ { .view = kPane } });
    const auto draws = DrawsOf(crate);
    ASSERT_THAT(draws, SizeIs(1U));

    for (const auto x : { -1.0F, -2.0F, 2.0F }) {
      crate.GetTransform().SetLocalScale({ x, 1.0F, 1.0F });
      ASSERT_TRUE(DrawNextFrame({ { .view = kPane } }));
      EXPECT_EQ(DrawsOf(crate), draws);
      EXPECT_EQ(
        RowOf(*draws.begin()).passes.IsSet(PassMaskBit::kReverseWinding),
        x < 0.0F);
    }
  }

  NOLINT_TEST_F(SceneDrawsTest, OtherShapeOnTheSameNodeIsDrawn)
  {
    auto crate
      = AddCrate(MakeGeometry("crate", { MakeMaterial("wood") }), kHere);
    DrawUntilReady({ { .view = kPane } });

    const auto barrel
      = MakeGeometry("barrel", { MakeMaterial("oak"), MakeMaterial("hoop") });
    crate.GetRenderable().Detach();
    crate.GetRenderable().SetGeometry(barrel);
    DrawUntilReady({ { .view = kPane } });
    EXPECT_THAT(DrawsOf(crate), SizeIs(2U));

    ASSERT_TRUE(Scene().DestroyNode(crate));
    ASSERT_TRUE(DrawNextFrame({ { .view = kPane } }));
    EXPECT_EQ(Prepared().GetDrawStats().ready, 0U);
  }

  //! Its draws are not there before its mesh is, and then exactly these.
  NOLINT_TEST_F(SceneDrawsTest, DrawsFollowTheMesh)
  {
    const auto other
      = AddCrate(MakeGeometry("barrel", { MakeMaterial("oak") }), kHere);
    DrawUntilReady({ { .view = kPane } });
    const auto crate
      = AddCrate(MakeGeometry("crate", { MakeMaterial("wood") }), kHere);
    ASSERT_TRUE(DrawNextFrame({ { .view = kPane } }));
    EXPECT_THAT(DrawsOf(crate), IsEmpty());
    EXPECT_FALSE(HasDraws(crate, LodIndex { 0U }));

    ASSERT_TRUE(DrawNextFrame({ { .view = kPane } }));
    EXPECT_THAT(DrawsOf(crate), SizeIs(1U));
    EXPECT_EQ(WrittenRows(), 1U);
    EXPECT_THAT(Prepared().Changed().All(),
      ElementsAre(Field(&ChangedShape::index, ShapeOf(crate))));
    EXPECT_THAT(DrawsOf(other), SizeIs(1U));
  }

  //! The holes are in the texture, so the shadow gets another outline.
  NOLINT_TEST_F(SceneDrawsTest, TextureWithHolesChangesOnlyTheShadow)
  {
    constexpr auto kLeaf = content::ResourceKey { 7U };
    constexpr auto kBark = content::ResourceKey { 8U };
    const auto leaf = AddCrate(
      MakeGeometry("leaf",
        { MakeMaterial("leaf", MaterialDomain::kMasked, false, kLeaf) }),
      kHere);
    AddCrate(MakeGeometry("trunk",
               { MakeMaterial("bark", MaterialDomain::kOpaque, false, kBark) }),
      kHere);
    DrawUntilReady({ { .view = kPane } });

    Textures().Show(kBark, { .index = ShaderVisibleIndex { 90U } });
    ASSERT_TRUE(DrawNextFrame({ { .view = kPane } }));
    EXPECT_EQ(WrittenRows(), 0U);
    EXPECT_THAT(Prepared().Changed().All(), IsEmpty());

    Textures().Show(kLeaf, { .index = ShaderVisibleIndex { 91U } });
    ASSERT_TRUE(DrawNextFrame({ { .view = kPane } }));
    EXPECT_EQ(WrittenRows(), 0U);
    EXPECT_THAT(Prepared().Changed().All(),
      ElementsAre(Field(&ChangedShape::index, ShapeOf(leaf))));
  }

  //! A bot is hit, and glows a little less in each frame. The others wear the
  //! same material. Its shadow is as before.
  NOLINT_TEST_F(SceneDrawsTest, AGlowThatChangesWritesOnlyItself)
  {
    const auto geometry
      = MakeGeometry("bot", { MakeMaterial("shell"), MakeMaterial("joints") });
    const auto bot = AddCrate(geometry, kHere);
    AddCrate(geometry, kHere);
    const auto shell = SurfaceOf(geometry, 0U);
    DrawUntilReady({ { .view = kPane } });
    const auto draws = DrawsOf(bot);
    const auto glow = [&](const float strength) -> void {
      ASSERT_TRUE(bot.GetRenderable().SetEffect(
        shell, { .glow = { strength, strength, strength } }));
      ASSERT_TRUE(DrawNextFrame({ { .view = kPane } }));
    };

    glow(2.0F);
    EXPECT_EQ(WrittenEffects(), 1U);
    EXPECT_GT(WrittenRows(), 0U) << "it names an effect now";
    for (const auto strength : { 1.5F, 1.0F, 0.5F }) {
      glow(strength);
      EXPECT_EQ(WrittenEffects(), 1U);
      EXPECT_EQ(WrittenRows(), 0U);
      EXPECT_THAT(Prepared().Changed().All(), IsEmpty());
    }
    glow(0.0F);
    EXPECT_EQ(WrittenEffects(), 0U);
    EXPECT_GT(WrittenRows(), 0U) << "it names none any more";
    EXPECT_EQ(DrawsOf(bot), draws);

    ASSERT_TRUE(DrawNextFrame({ { .view = kPane } }));
    EXPECT_EQ(CommandListCount(), 0U);
  }

  //! It goes to the pipeline that can leave out pixels, and its shadow is drawn
  //! again only when it gets lighter.
  NOLINT_TEST_F(SceneDrawsTest, WhatDissolvesHasAnotherShadowInNineSteps)
  {
    const auto geometry = MakeGeometry("bot", { MakeMaterial("shell") });
    const auto bot = AddCrate(geometry, kHere);
    const auto shell = SurfaceOf(geometry, 0U);
    DrawUntilReady({ { .view = kPane } });
    const auto dissolve = [&](const float opacity) -> void {
      ASSERT_TRUE(bot.GetRenderable().SetEffect(shell, { .opacity = opacity }));
      ASSERT_TRUE(DrawNextFrame({ { .view = kPane } }));
    };
    const auto is_masked = [&]() -> bool {
      return RowOf(*DrawsOf(bot).begin()).passes.IsSet(PassMaskBit::kMasked);
    };
    EXPECT_FALSE(is_masked());

    dissolve(0.99F);
    EXPECT_TRUE(is_masked());
    EXPECT_THAT(Prepared().Changed().All(), SizeIs(1U));

    constexpr auto kFrames = 90U;
    auto shadows = 0U;
    for (auto i = 1U; i <= kFrames; ++i) {
      dissolve(0.99F * static_cast<float>(kFrames - i) / kFrames);
      EXPECT_EQ(WrittenRows(), 0U);
      shadows += Prepared().Changed().All().empty() ? 0U : 1U;
    }
    EXPECT_EQ(shadows, 9U);

    dissolve(1.0F);
    EXPECT_FALSE(is_masked());
  }

  //! Glass is transparent already, and throws no shadow.
  NOLINT_TEST_F(SceneDrawsTest, WhatIsTransparentStaysInItsPass)
  {
    const auto geometry = MakeGeometry(
      "window", { MakeMaterial("glass", MaterialDomain::kAlphaBlended) });
    const auto window = AddCrate(geometry, kHere);
    DrawUntilReady({ { .view = kPane } });

    for (const auto opacity : { 0.9F, 0.5F, 0.1F }) {
      ASSERT_TRUE(window.GetRenderable().SetEffect(
        SurfaceOf(geometry, 0U), { .opacity = opacity }));
      ASSERT_TRUE(DrawNextFrame({ { .view = kPane } }));
      const auto passes = RowOf(*DrawsOf(window).begin()).passes;
      EXPECT_TRUE(passes.IsSet(PassMaskBit::kTransparent));
      EXPECT_FALSE(passes.IsSet(PassMaskBit::kMasked));
    }
    EXPECT_THAT(Prepared().Changed().All(), IsEmpty());
  }

  //! A bot changes its look, its place and its effect in one frame, and one is
  //! made in two effects at once. The fixture looks if all of it is there.
  NOLINT_TEST_F(SceneDrawsTest, EffectsComeTogetherWithOtherChanges)
  {
    const auto geometry = MakeGeometry(
      "bot", { MakeMaterial("shell"), MakeMaterial("joints") }, 2U);
    auto bot = AddCrate(geometry, kHere);
    const auto shell = SurfaceOf(geometry, 0U);
    DrawUntilReady({ { .view = kPane } });

    ASSERT_TRUE(bot.GetTransform().SetLocalPosition({ 1.0F, 0.0F, 0.0F }));
    ASSERT_TRUE(
      bot.GetRenderable().SetMaterialOverride(shell, MakeMaterial("gold")));
    ASSERT_TRUE(bot.GetRenderable().SetEffect(
      shell, { .tint = { 0.5F, 0.5F, 1.0F }, .opacity = 0.5F }));
    ASSERT_TRUE(DrawNextFrame({ { .view = kPane } }));
    EXPECT_EQ(WrittenEffects(), 1U);

    // Farther away, it is shown at another LOD, with the same effect.
    for (auto i = 0U; i < 3U; ++i) {
      ASSERT_TRUE(
        DrawNextFrame({ { .view = kPane, .camera = { -60.0F, 0.0F, 0.0F } } }));
    }

    // It changes while nobody sees it.
    ASSERT_TRUE(
      bot.GetFlags().SetLocalValue(scene::SceneNodeFlags::kVisible, false));
    ASSERT_TRUE(DrawNextFrame({ { .view = kPane } }));
    ASSERT_TRUE(bot.GetRenderable().SetEffect(shell, {}));
    ASSERT_TRUE(DrawNextFrame({ { .view = kPane } }));
    ASSERT_TRUE(
      bot.GetFlags().SetLocalValue(scene::SceneNodeFlags::kVisible, true));
    ASSERT_TRUE(DrawNextFrame({ { .view = kPane } }));
    EXPECT_THAT(DrawsOf(bot), ::testing::Not(IsEmpty()));

    // Its effect goes with it.
    ASSERT_TRUE(bot.GetRenderable().SetEffect(shell, { .opacity = 0.5F }));
    ASSERT_TRUE(DrawNextFrame({ { .view = kPane } }));
    ASSERT_TRUE(Scene().DestroyNode(bot));
    ASSERT_TRUE(DrawNextFrame({ { .view = kPane } }));
  }

  NOLINT_TEST_F(SceneDrawsTest, TransparentDrawsGoFromFarToNear)
  {
    const auto glass = MakeGeometry(
      "window", { MakeMaterial("glass", MaterialDomain::kAlphaBlended) });
    const auto first = AddCrate(glass, { 10.0F, 0.0F, 0.0F });
    const auto second = AddCrate(glass, { 20.0F, 0.0F, 0.0F });
    DrawUntilReady({ { .view = kPane } });
    const auto of_first = *DrawsOf(first).begin();
    const auto of_second = *DrawsOf(second).begin();
    const auto list
      = [&] { return Prepared().View(kPane).draws.Transparent(); };
    EXPECT_THAT(list(), ElementsAre(of_second, of_first));

    ASSERT_TRUE(
      DrawNextFrame({ { .view = kPane, .camera = { 1.0F, 0.0F, 0.0F } } }));
    EXPECT_EQ(CommandListCount(), 0U) << "the order is the same";

    ASSERT_TRUE(DrawNextFrame({ {
      .view = kPane,
      .camera = { 40.0F, 0.0F, 0.0F },
      .direction = { -1.0F, 0.0F, 0.0F },
    } }));
    EXPECT_THAT(list(), ElementsAre(of_first, of_second));
    EXPECT_EQ(CommandListCount(), 1U);
    EXPECT_EQ(WrittenRows(), 0U);
  }

  //! What lies at the side is not deeper in the picture, however far it is.
  NOLINT_TEST_F(SceneDrawsTest, TransparentDrawsGoByTheirDepthInThePicture)
  {
    const auto glass = MakeGeometry(
      "window", { MakeMaterial("glass", MaterialDomain::kAlphaBlended) });
    const auto ahead = AddCrate(glass, { 10.0F, 0.0F, 0.0F });
    const auto aside = AddCrate(glass, { 5.0F, 100.0F, 0.0F });
    DrawUntilReady({ { .view = kPane } });
    EXPECT_THAT(Prepared().View(kPane).draws.Transparent(),
      ElementsAre(*DrawsOf(ahead).begin(), *DrawsOf(aside).begin()));
  }

  //! Nothing more has to change for the next frame to be right.
  NOLINT_TEST_F(SceneDrawsTest, DrawsThatCouldNotBeSentAreSentTheNextTime)
  {
    const auto geometry = MakeGeometry("crate", { MakeMaterial("wood") });
    AddCrate(geometry, kHere);
    DrawUntilReady({ { .view = kPane } });

    const auto added = AddCrate(geometry, kHere);
    Gfx().SetFailSubmission(true);
    EXPECT_FALSE(DrawNextFrame({ { .view = kPane } }));
    const auto draws = DrawsOf(added);
    EXPECT_THAT(draws, SizeIs(1U));
    Gfx().SetFailSubmission(false);
    ASSERT_TRUE(DrawNextFrame({ { .view = kPane } }));
    EXPECT_EQ(DrawsOf(added), draws);
    EXPECT_EQ(WrittenRows(), 1U);
  }

} // namespace
} // namespace oxygen::vortex::testing
