//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <exception>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <fmt/format.h>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Content/ContentMounts.h>
#include <Oxygen/Content/IAssetLoader.h>
#include <Oxygen/Content/InputContextHydration.h>
#include <Oxygen/Content/ResidencyPolicy.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/SceneAsset.h>
#include <Oxygen/OxCo/Algorithms.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Event.h>
#include <Oxygen/OxCo/Nursery.h>
#include <Oxygen/PhysicsModule/CookedScenePhysics.h>
#include <Oxygen/PhysicsModule/PhysicsModule.h>
#include <Oxygen/Player/GameContent.h>
#include <Oxygen/Player/PlaySession.h>
#include <Oxygen/Player/SceneFailure.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/SceneInstantiation/SceneInstantiation.h>
#include <Oxygen/Scripting/Analysis/ScriptDiagnostic.h>
#include <Oxygen/Scripting/Attachment/SceneScriptAttachment.h>
#include <Oxygen/Scripting/Resolver/ScriptSourceResolver.h>

namespace oxygen::player {

namespace {

  //! A scene that is built, and does not play yet.
  struct LoadedScene {
    std::shared_ptr<const data::SceneAsset> asset;
    //! Has an active camera.
    std::shared_ptr<scene::Scene> scene;
    //! The nodes of the scene, by their index in its file.
    std::vector<scene::SceneNode> nodes;
    //! Null when the scene has no physics.
    std::shared_ptr<const physics::CookedScenePhysics> physics;
    std::vector<content::StartingInputContext> input_contexts;
    std::vector<instantiation::SceneInstantiationIssue> issues;
    std::vector<scripting::ScriptDiagnostic> script_diagnostics;
  };

  using LoadResult = Result<LoadedScene, SceneFailure>;

  auto PhysicsFailure(const std::string_view scene_path,
    const physics::ScenePhysicsFailure& failure) -> SceneFailure
  {
    return {
      .message = fmt::format("the physics of the scene '{}' cannot be used: {}",
        scene_path, failure.message),
    };
  }

  auto FindMountedScene(const content::IAssetLoader& loader,
    const std::string_view virtual_path) -> std::optional<data::AssetKey>
  {
    for (const auto& entry : loader.EnumerateMountedScenes()) {
      if (entry.virtual_path == virtual_path) {
        return entry.scene_key;
      }
    }
    return std::nullopt;
  }

  //! Mounts the content as one set: all of it, or none.
  auto Mount(const observer_ptr<content::IAssetLoader> loader,
    std::vector<content::ContentMount> mounts)
    -> co::Co<std::optional<SceneFailure>>
  {
    try {
      // There is no scene yet, so nothing starts new loads until the commit.
      co_await loader->WaitForPendingLoadsAsync();
      auto prepared = co_await loader->PrepareMountsAsync(std::move(mounts));
      co_await loader->WaitForPendingLoadsAsync();
      auto retirement = loader->CommitPreparedMounts(std::move(prepared));
      retirement.Finish();
      co_return std::nullopt;
    } catch (const std::exception&) {
      co_return MountFailure(std::current_exception());
    }
  }

  //! Builds the scene from the content that is mounted.
  auto Build(PlaySession::Services services, std::string scene_path)
    -> co::Co<LoadResult>
  {
    const auto loader = services.loader;
    const auto key = FindMountedScene(*loader, scene_path);
    if (!key.has_value()) {
      co_return Err(SceneFailure {
        .message
        = fmt::format("no mounted content has a scene at '{}'", scene_path),
      });
    }
    const auto request
      = content::LoadRequest { .scope = loader->BeginLoadScope() };
    const auto asset = co_await loader->LoadSceneAsync(*key, request);
    if (!asset) {
      co_return Err(SceneFailure {
        .message
        = fmt::format("the scene '{}' could not be loaded", scene_path),
      });
    }
    if (asset->IsModelScene()) {
      co_return Err(SceneFailure {
        .reason = SceneFailure::Reason::kModelScene,
        .message = fmt::format(
          "the scene '{}' is a model; play a scene that instances it",
          scene_path),
      });
    }
    auto physics = co_await physics::LoadScenePhysics(loader, asset, request);
    if (!physics) {
      co_return Err(PhysicsFailure(scene_path, physics.error()));
    }

    auto scene = std::make_shared<scene::Scene>(
      std::filesystem::path(scene_path).stem().string());
    // The scene is shown only once it is built. Collect its mutations from the
    // start, so observers that register when it is published receive them.
    scene->CollectMutationsStart();

    const auto resolver = scripting::ScriptSourceResolver(services.path_finder);
    const auto scripts = scripting::SceneScriptAttachment(*loader, resolver,
      services.compiler, std::move(services.on_late_diagnostic));
    auto instance = co_await instantiation::Instantiate(
      instantiation::SceneInstantiationRequest {
        .asset = asset,
        .target = observer_ptr { scene.get() },
        .scripts = observer_ptr { &scripts },
      },
      *loader);
    if (!scene->ActiveCamera().has_value()) {
      co_return Err(SceneFailure {
        .message = "the scene has no camera to view it through",
        .issues = std::move(instance.issues),
      });
    }

    auto loaded = LoadedScene {
      .asset = asset,
      .scene = std::move(scene),
      .nodes = std::move(instance.nodes),
      .physics = physics.move_value(),
      .input_contexts = std::move(instance.input_contexts),
      .issues = std::move(instance.issues),
      .script_diagnostics = {},
    };
    for (auto& slot : instance.scripts) {
      for (auto& diagnostic : slot.diagnostics) {
        loaded.script_diagnostics.push_back(std::move(diagnostic));
      }
    }
    co_return Ok(std::move(loaded));
  }

  auto Load(PlaySession::Services services, GameContent content)
    -> co::Co<LoadResult>
  {
    try {
      if (!content.mounts.empty()) {
        auto refused
          = co_await Mount(services.loader, std::move(content.mounts));
        if (refused) {
          co_return Err(std::move(*refused));
        }
      }
      co_return co_await Build(std::move(services), std::move(content.scene));
    } catch (const std::exception& ex) {
      co_return Err(SceneFailure {
        .message = fmt::format("the scene failed to load: {}", ex.what()),
      });
    }
  }

} // namespace

struct PlaySession::Loading {
  //! Calls the task off, at the point where it waits.
  co::Event cancel;
  //! None until the task has finished.
  std::optional<LoadResult> result;

  static auto Run(std::shared_ptr<Loading> loading, Services services,
    GameContent content) -> co::Co<>
  {
    auto outcome = co_await co::AnyOf(
      Load(std::move(services), std::move(content)), loading->cancel);
    if (auto& result = std::get<0>(outcome)) {
      loading->result.emplace(std::move(*result));
    }
  }
};

PlaySession::PlaySession(GameContent content)
  : content_(std::move(content))
{
}

PlaySession::~PlaySession() { End(); }

auto PlaySession::Prepare(co::Nursery& nursery, Services services) -> void
{
  CHECK_F(state_ == State::kWaiting && loading_ == nullptr,
    "a session is prepared once, and before it begins");
  physics_ = services.physics;
  auto loading = std::make_shared<Loading>();
  nursery.Start(&Loading::Run, loading, std::move(services), content_);
  loading_ = std::move(loading);
}

auto PlaySession::Begin(co::Nursery& nursery, Services services) -> void
{
  CHECK_F(state_ == State::kWaiting, "a session begins once");
  if (loading_ == nullptr) {
    Prepare(nursery, std::move(services));
  }
  state_ = State::kLoading;
}

// Its files are there. The code of its scripts may still be compiled.
auto PlaySession::IsPrepared() const -> bool
{
  if (loading_ == nullptr || !loading_->result) {
    return false;
  }
  const auto& loaded = *loading_->result;
  return !loaded || !scripting::HasScriptsInCompilation(*loaded->scene);
}

auto PlaySession::Update() -> bool
{
  if (state_ != State::kLoading || !IsPrepared()) {
    return false;
  }
  auto finished = std::exchange(loading_->result, std::nullopt);
  loading_.reset();
  auto& result = *finished;
  if (!result) {
    Fail(std::move(result).error());
    return true;
  }

  auto& loaded = *result;
  if (loaded.physics) {
    const auto started = physics_->StartScenePhysics(
      *loaded.scene, loaded.nodes, *loaded.physics);
    if (!started) {
      auto failure = PhysicsFailure(content_.scene, started.error());
      failure.issues = std::move(loaded.issues);
      loaded.scene.reset();
      Fail(std::move(failure));
      return true;
    }
  }
  scene_asset_ = std::move(loaded.asset);
  scene_ = std::move(loaded.scene);
  input_contexts_ = std::move(loaded.input_contexts);
  issues_ = std::move(loaded.issues);
  script_diagnostics_ = std::move(loaded.script_diagnostics);
  state_ = State::kPlaying;
  decided_.Trigger();
  return true;
}

auto PlaySession::Fail(SceneFailure failure) -> void
{
  failure_ = std::move(failure);
  state_ = State::kFailed;
  decided_.Trigger();
}

auto PlaySession::End() -> void
{
  if (state_ == State::kEnded) {
    return;
  }
  state_ = State::kEnded;
  if (loading_) {
    // The task stops where it waits. A file that arrives late finds nobody who
    // is interested in it.
    std::exchange(loading_, nullptr)->cancel.Trigger();
  }
  scene_.reset();
  scene_asset_.reset();
  input_contexts_.clear();
  issues_.clear();
  script_diagnostics_.clear();
  decided_.Trigger();
}

auto PlaySession::TakeInputContexts()
  -> std::vector<content::StartingInputContext>
{
  return std::exchange(input_contexts_, {});
}

} // namespace oxygen::player
