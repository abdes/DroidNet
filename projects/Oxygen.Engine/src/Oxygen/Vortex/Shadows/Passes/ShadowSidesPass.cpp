//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Bindless/Generated.RootSignature.D3D12.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/ShaderType.h>
#include <Oxygen/Graphics/Common/Buffer.h>
#include <Oxygen/Graphics/Common/CommandRecorder.h>
#include <Oxygen/Graphics/Common/CommandRecording.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Graphics/Common/PipelineState.h>
#include <Oxygen/Graphics/Common/ResourceRegistry.h>
#include <Oxygen/Graphics/Common/Submission.h>
#include <Oxygen/Graphics/Common/Texture.h>
#include <Oxygen/Graphics/Common/Types/ClearFlags.h>
#include <Oxygen/Graphics/Common/Types/QueueRole.h>
#include <Oxygen/Graphics/Common/Types/ResourceStates.h>
#include <Oxygen/Profiling/GpuEventScope.h>
#include <Oxygen/Profiling/ProfileScope.h>
#include <Oxygen/Vortex/Diagnostics/Internal/GpuWorkStageTable.h>
#include <Oxygen/Vortex/Internal/BindlessRootBindings.h>
#include <Oxygen/Vortex/Internal/MeshRasterState.h>
#include <Oxygen/Vortex/Internal/StructuredGpuBuffer.h>
#include <Oxygen/Vortex/PreparedSceneFrame.h>
#include <Oxygen/Vortex/Renderer.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Occlusion/Internal/IndirectListBuilder.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Occlusion/Internal/ListedRuns.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowProjection.h>
#include <Oxygen/Vortex/Shadows/Internal/ShadowDepthDraws.h>
#include <Oxygen/Vortex/Shadows/Internal/SharedShadowMap.h>
#include <Oxygen/Vortex/Shadows/Passes/Generated.ShadowPassContracts.h>
#include <Oxygen/Vortex/Shadows/Passes/ShadowSidesPass.h>
#include <Oxygen/Vortex/Shadows/Types/FrameShadowInputs.h>
#include <Oxygen/Vortex/Shadows/Types/Generated.ShadowContracts.h>
#include <Oxygen/Vortex/Types/DrawRun.h>
#include <Oxygen/Vortex/Upload/TransientStructuredBuffer.h>

namespace oxygen::vortex::shadows {

namespace {

  namespace bindless_d3d12 = oxygen::bindless::generated::d3d12;
  using internal::ShadowMapVersion;
  using internal::ShadowSides;
  using internal::SharedShadowBacking;
  using occlusion::internal::IndirectDrawCommand;
  using vortex::internal::MeshRasterState;
  using vortex::internal::RasterStateOf;

  constexpr auto kRootConstants
    = static_cast<std::uint32_t>(bindless_d3d12::RootParam::kRootConstants);
  //! Threads of a group of `ShadowSidesFindCS`, one for each draw.
  constexpr auto kDrawsPerGroup = 64U;
  //! Threads of a group of `ShadowSidesResetCS`, one for each batch.
  constexpr auto kCountsPerGroup = 64U;

  constexpr auto GroupsFor(const std::uint32_t count, const std::uint32_t size)
    -> std::uint32_t
  {
    return (count / size) + (count % size != 0U ? 1U : 0U);
  }

  //! One dispatch and one indirect draw.
  struct Batch {
    observer_ptr<const SharedShadowBacking> backing;
    MeshRasterState raster_state;
    std::uint32_t light_count { 0U };
    //! The most pairs that it can have.
    std::uint32_t room { 0U };
  };

  //! Batches that use the buffer of pairs at the same time.
  struct Round {
    std::uint32_t first_batch { 0U };
    std::uint32_t batch_count { 0U };
  };

  //! Sides of one map that get the same casters.
  struct SidesToDraw {
    std::shared_ptr<ShadowMapVersion> map;
    ShadowSides sides;
    std::uint32_t casters { 0U }; //!< As in `ShadowSide`.
  };

  //! All that the GPU gets for one job, and the commands that go with it.
  struct Job {
    //! What is drawn before the copies: still maps, and sides without a copy.
    std::vector<SidesToDraw> whole;
    std::vector<SidesToDraw> moving; //!< On the copies.

    std::vector<ShadowSide> sides;
    std::vector<ShadowSideLight> lights;
    std::vector<ShadowSideBatch> gpu_batches;
    std::vector<Batch> batches; //!< As many as `gpu_batches`.
    std::vector<Round> whole_rounds;
    std::vector<Round> moving_rounds;
    //! Pairs that the largest round needs.
    std::uint32_t pair_room { 0U };
  };

  //! Calls `visit` with the number of each side.
  auto ForEachSide(const ShadowSides sides,
    const std::invocable<std::uint32_t> auto& visit) -> void
  {
    for (auto side = 0U; side < sides.size(); ++side) {
      if (sides.test(side)) {
        visit(side);
      }
    }
  }

  //! Sides that come one after the other.
  struct SideRun {
    std::uint32_t first { 0U };
    std::uint32_t count { 0U };
  };

  //! Calls `visit` with each run of sides, as long as it can be.
  auto ForEachRun(
    const ShadowSides sides, const std::invocable<SideRun> auto& visit) -> void
  {
    auto run = SideRun {};
    ForEachSide(sides, [&](const std::uint32_t side) -> void {
      if (run.count != 0U && side != run.first + run.count) {
        visit(std::exchange(run, {}));
      }
      run = { .first = side - run.count, .count = run.count + 1U };
    });
    if (run.count != 0U) {
      visit(run);
    }
  }

  auto LayerOf(const ShadowMapVersion& map, const std::uint32_t side)
    -> std::uint32_t
  {
    const auto& slot = *map.slot;
    return (slot.offset * (slot.backing->cube ? kCubeLocalShadowFaceCount : 1U))
      + side;
  }

  //! Calls `visit` with the texture of each map that there is. Maps in one
  //! texture that come one after the other are one call.
  auto ForEachTexture(std::ranges::input_range auto&& maps,
    const std::invocable<const graphics::Texture&> auto& visit) -> void
  {
    auto last = observer_ptr<const graphics::Texture> {};
    for (const auto& map : maps) {
      if (map == nullptr || map->slot->backing->texture.get() == last.get()) {
        continue;
      }
      last.reset(map->slot->backing->texture.get());
      visit(*last);
    }
  }

  //! What is drawn, with the maps in one texture one after the other.
  auto PlanJob(const std::span<const ShadowMapWork> work) -> Job
  {
    auto job = Job {};
    const auto add
      = [](std::vector<SidesToDraw>& to, SidesToDraw drawing) -> void {
      if (drawing.sides.any()) {
        to.push_back(std::move(drawing));
      }
    };
    for (const auto& map : work) {
      add(job.whole,
        {
          .map = map.still_map,
          .sides = map.still_outdated,
          .casters = kShadowCastersStill,
        });
      add(job.whole,
        {
          .map = map.map,
          .sides = map.outdated & ~map.copied,
          .casters = kShadowCastersStill | kShadowCastersMoving,
        });
      add(job.moving,
        {
          .map = map.map,
          .sides = map.copied,
          .casters = kShadowCastersMoving,
        });
    }
    for (auto* drawings : { &job.whole, &job.moving }) {
      std::ranges::stable_sort(
        *drawings, {}, [](const SidesToDraw& drawing) -> const void* {
          return drawing.map->slot->backing.get();
        });
    }
    return job;
  }

  //! Adds the sides, as the depths of their map are described.
  auto AddSides(const SidesToDraw& drawing, Job& job) -> void
  {
    const auto& map = *drawing.map;
    const auto& depth = map.depth;
    const auto reach = depth.position_and_inverse_range;
    job.lights.push_back({
      .reach = glm::vec4 { glm::vec3 { reach }, 1.0F / reach.w },
      .first_side = static_cast<std::uint32_t>(job.sides.size()),
      .side_count = static_cast<std::uint32_t>(drawing.sides.count()),
    });
    ForEachSide(drawing.sides, [&](const std::uint32_t side) -> void {
      job.sides.push_back({
        .light_view_projection = depth.matrices.at(side),
        .shadow_bias_parameters = depth.bias,
        .light_direction_to_source = depth.direction,
        .light_position_and_inv_range = reach,
        .layer = LayerOf(map, side),
        .casters = drawing.casters,
      });
    });
  }

  //! Cuts the work into rounds that have room for all pairs that can be.
  /*!
   A map can give at most one pair for each draw and side, so nothing is ever
   left out. A map that alone needs more than `round_pairs` has a round for
   itself, and the buffer is as large as that round needs.
  */
  auto PlanRounds(const std::span<const SidesToDraw> drawings,
    const std::span<const DrawRun> runs, const std::uint32_t round_pairs,
    Job& job) -> std::vector<Round>
  {
    auto rounds = std::vector<Round> {};
    const auto draw_count = occlusion::internal::DrawCountOf(runs);
    auto used = 0U; // pairs of this round
    auto left = 0U;
    const auto sides_of = [&](const std::size_t index) -> std::uint32_t {
      return static_cast<std::uint32_t>(drawings[index].sides.count());
    };
    auto first = std::size_t { 0U };
    while (first < drawings.size()) {
      const auto& backing = drawings[first].map->slot->backing;
      const auto first_room = sides_of(first) * draw_count;
      if (first_room > left) {
        rounds.push_back({
          .first_batch = static_cast<std::uint32_t>(job.batches.size()),
        });
        used = 0U;
        left = (std::max)(round_pairs, first_room);
      }
      // This map, and those after it in the same texture that still fit.
      const auto first_light = static_cast<std::uint32_t>(job.lights.size());
      auto side_count = 0U;
      auto end = first;
      while (end < drawings.size()
        && drawings[end].map->slot->backing == backing
        && (side_count + sides_of(end)) * draw_count <= left) {
        side_count += sides_of(end);
        AddSides(drawings[end], job);
        ++end;
      }
      for (const auto& run : runs) {
        const auto room = side_count * run.count;
        job.gpu_batches.push_back({
          .list_srv = run.list,
          .first_in_list = run.first,
          .draw_count = run.count,
          .first_light = first_light,
          .first_pair = used,
          .count_index = static_cast<std::uint32_t>(job.batches.size()),
        });
        job.batches.push_back({
          .backing = observer_ptr<const SharedShadowBacking> { backing.get() },
          .raster_state = RasterStateOf(run.state),
          .light_count = static_cast<std::uint32_t>(end - first),
          .room = room,
        });
        ++rounds.back().batch_count;
        used += room;
      }
      left -= side_count * draw_count;
      job.pair_room = (std::max)(job.pair_room, used);
      first = end;
    }
    return rounds;
  }

  //! Keeps the maps alive for the GPU, and everybody else away from them until
  //! the job is submitted.
  auto AttachMaps(const std::span<const ShadowMapWork> work,
    graphics::CommandRecorder& recorder, graphics::ResourceRegistry& registry)
    -> void
  {
    using enum internal::ShadowUseMode;
    for (const auto& map : work) {
      internal::AttachShadowUse(map.map, kWrite, recorder, registry);
      if (map.still_map != nullptr) {
        // It is read alone. What reads together with views cannot be in one
        // recording with a write to the same texture.
        internal::AttachShadowUse(map.still_map,
          map.still_outdated.any() ? kWrite : kReadback, recorder, registry);
      }
    }
  }

  auto TrackFromKnownOrCommon(
    graphics::CommandRecorder& recorder, const graphics::Buffer& buffer) -> void
  {
    if (!recorder.IsResourceTracked(buffer)
      && !recorder.AdoptKnownResourceState(buffer)) {
      recorder.BeginTrackingResourceState(
        buffer, graphics::ResourceStates::kCommon, true);
    }
  }

  auto MakeComputePipeline(const char* entry_point)
    -> graphics::ComputePipelineDesc
  {
    return graphics::ComputePipelineDesc::Builder {}
      .SetComputeShader({
        .stage = ShaderType::kCompute,
        .source_path = "Vortex/Services/Shadows/ShadowSides.hlsl",
        .entry_point = entry_point,
      })
      .SetRootBindings(vortex::internal::BuildVortexRootBindings())
      .SetDebugName(std::string { "Vortex.Shadows." } + entry_point)
      .Build();
  }

} // namespace

struct ShadowSidesPass::Impl {
  Impl(Renderer& owner, const std::uint32_t pairs_per_round)
    : renderer(owner)
    , round_pairs(pairs_per_round)
    , sides(MakeUpload(sizeof(ShadowSide), "ShadowSides.Sides"))
    , lights(MakeUpload(sizeof(ShadowSideLight), "ShadowSides.Lights"))
    , batches(MakeUpload(sizeof(ShadowSideBatch), "ShadowSides.Batches"))
    , constants(
        MakeUpload(sizeof(ShadowSidesPassConstants), "ShadowSides.Constants"))
    , pairs("ShadowSides.Pairs", sizeof(ShadowSidePair))
    , commands("ShadowSides.Commands", sizeof(IndirectDrawCommand),
        graphics::BufferUsage::kIndirect)
    , counts("ShadowSides.Counts", sizeof(std::uint32_t),
        graphics::BufferUsage::kIndirect)
  {
  }

  Renderer& renderer;
  std::uint32_t round_pairs;
  upload::TransientStructuredBuffer sides;
  upload::TransientStructuredBuffer lights;
  upload::TransientStructuredBuffer batches;
  upload::TransientStructuredBuffer constants;
  //! Used again in each round, and by each job.
  vortex::internal::StructuredGpuBuffer pairs;
  vortex::internal::StructuredGpuBuffer commands;
  //! One for each batch of a job.
  vortex::internal::StructuredGpuBuffer counts;

  auto MakeUpload(const std::size_t stride, const char* name) const
    -> upload::TransientStructuredBuffer
  {
    return { observer_ptr { renderer.GetGraphics().get() },
      renderer.GetLightingStagingProvider(), static_cast<std::uint32_t>(stride),
      observer_ptr { &renderer.GetInlineTransfersCoordinator() }, name };
  }

  //! Sends `values`; the index of their view, invalid on failure.
  template <typename T>
  static auto Upload(upload::TransientStructuredBuffer& buffer,
    const std::vector<T>& values) -> ShaderVisibleIndex
  {
    auto allocation
      = buffer.Allocate(static_cast<std::uint32_t>(values.size()));
    return allocation && allocation->TryWriteRange(std::span { values })
      ? allocation->srv
      : kInvalidShaderVisibleIndex;
  }

  //! Makes room for the pairs and sends the job; the index of its constants,
  //! invalid on failure.
  auto Publish(const Job& job, const PreparedViewShadowInput& view)
    -> ShaderVisibleIndex
  {
    const auto gfx = renderer.GetGraphics();
    const auto batch_count = static_cast<std::uint32_t>(job.batches.size());
    if (!pairs.Ensure(gfx, job.pair_room)
      || !commands.Ensure(gfx, job.pair_room)
      || !counts.Ensure(gfx, batch_count)) {
      return kInvalidShaderVisibleIndex;
    }
    const auto inputs = ShadowSidesPassConstants {
      .draw_frame_slot = view.draw_frame_slot,
      .shown_lods_srv = view.prepared_scene->bindless_shown_lods_slot,
      .lights_srv = Upload(lights, job.lights),
      .sides_srv = Upload(sides, job.sides),
      .batches_srv = Upload(batches, job.gpu_batches),
      .pairs_srv = pairs.GetSrv(),
      .pairs_uav = pairs.GetUav(),
      .commands_uav = commands.GetUav(),
      .counts_uav = counts.GetUav(),
      .count_total = batch_count,
    };
    const auto uploaded = std::ranges::all_of(
      std::array {
        inputs.lights_srv,
        inputs.sides_srv,
        inputs.batches_srv,
      },
      [](const auto index) -> bool { return index.IsValid(); });
    auto allocation = constants.Allocate(1U);
    return uploaded && allocation && allocation->TryWriteObject(inputs)
      ? allocation->srv
      : kInvalidShaderVisibleIndex;
  }

  //! Clears these sides, and nothing else in their textures.
  static auto Clear(graphics::CommandRecorder& recorder,
    const std::span<const SidesToDraw> drawings) -> void
  {
    RequireDepthWrite(recorder, drawings);
    for (const auto& [map, sides, _] : drawings) {
      const auto& backing = *map->slot->backing;
      const auto clear = [&](const graphics::NativeView& dsv) -> void {
        recorder.ClearDepthStencilView(
          *backing.texture, dsv, graphics::ClearFlags::kDepth, 0.0F, 0U);
      };
      if (sides == internal::AllSides(backing.cube)) {
        clear(backing.map_dsvs.at(map->slot->offset));
        continue;
      }
      ForEachSide(sides, [&](const std::uint32_t side) -> void {
        clear(backing.layer_dsvs.at(LayerOf(*map, side)));
      });
    }
  }

  static auto RequireDepthWrite(graphics::CommandRecorder& recorder,
    const std::span<const SidesToDraw> drawings) -> void
  {
    ForEachTexture(drawings | std::views::transform(&SidesToDraw::map),
      [&](const graphics::Texture& texture) -> void {
        recorder.RequireResourceState(
          texture, graphics::ResourceStates::kDepthWrite);
      });
    recorder.FlushBarriers();
  }

  //! Copies sides from still maps into the maps that views read.
  static auto Copy(graphics::CommandRecorder& recorder,
    const std::span<const ShadowMapWork> work) -> void
  {
    auto copying = work
      | std::views::filter(
        [](const ShadowMapWork& map) -> bool { return map.copied.any(); });
    ForEachTexture(copying | std::views::transform(&ShadowMapWork::still_map),
      [&](const graphics::Texture& texture) -> void {
        recorder.RequireResourceState(
          texture, graphics::ResourceStates::kCopySource);
      });
    ForEachTexture(copying | std::views::transform(&ShadowMapWork::map),
      [&](const graphics::Texture& texture) -> void {
        recorder.RequireResourceState(
          texture, graphics::ResourceStates::kCopyDest);
      });
    recorder.FlushBarriers();
    const auto layers
      = [](const ShadowMapVersion& map,
          const SideRun run) -> graphics::TextureSubResourceSet {
      return {
        .base_mip_level = 0U,
        .num_mip_levels = 1U,
        .base_array_slice = LayerOf(map, run.first),
        .num_array_slices = run.count,
      };
    };
    for (const auto& map : copying) {
      ForEachRun(map.copied, [&](const SideRun run) -> void {
        recorder.CopyTexture(*map.still_map->slot->backing->texture, {},
          layers(*map.still_map, run), *map.map->slot->backing->texture, {},
          layers(*map.map, run));
      });
    }
  }

  //! Lets the GPU find the pairs of a round, and write their commands.
  auto FindPairs(graphics::CommandRecorder& recorder, const Job& job,
    const Round& round, const ShaderVisibleIndex constants_srv) const -> void
  {
    static const auto kPipeline = MakeComputePipeline("ShadowSidesFindCS");
    for (const auto* buffer : { &pairs, &commands, &counts }) {
      recorder.RequireResourceState(
        *buffer->GetBuffer(), graphics::ResourceStates::kUnorderedAccess);
    }
    recorder.FlushBarriers();
    recorder.SetPipelineState(kPipeline);
    BindCompute(recorder, constants_srv);
    for (auto i = 0U; i < round.batch_count; ++i) {
      const auto index = round.first_batch + i;
      recorder.SetComputeRoot32BitConstant(kRootConstants, index, 0U);
      recorder.Dispatch(
        GroupsFor(job.gpu_batches.at(index).draw_count, kDrawsPerGroup),
        job.batches.at(index).light_count, 1U);
    }
    recorder.RequireResourceState(
      *pairs.GetBuffer(), graphics::ResourceStates::kShaderResource);
    recorder.RequireResourceState(
      *commands.GetBuffer(), graphics::ResourceStates::kIndirectArgument);
    recorder.RequireResourceState(
      *counts.GetBuffer(), graphics::ResourceStates::kIndirectArgument);
    recorder.FlushBarriers();
  }

  //! Draws the pairs of a round, each into the layer of its side.
  auto DrawPairs(graphics::CommandRecorder& recorder, const Job& job,
    const Round& round, const ShaderVisibleIndex constants_srv) const -> void
  {
    auto bound = observer_ptr<const SharedShadowBacking> {};
    for (auto i = 0U; i < round.batch_count; ++i) {
      const auto index = round.first_batch + i;
      const auto& batch = job.batches.at(index);
      const auto& surface = batch.backing->texture->GetDescriptor();
      if (batch.backing != bound) {
        bound = batch.backing;
        recorder.SetRenderTargets({}, bound->all_layers_dsv);
        recorder.SetViewport({
          .width = static_cast<float>(surface.width),
          .height = static_cast<float>(surface.height),
        });
        recorder.SetScissors({
          .right = static_cast<std::int32_t>(surface.width),
          .bottom = static_cast<std::int32_t>(surface.height),
        });
      }
      recorder.SetPipelineState(internal::MakeShadowDepthPipeline(
        surface, batch.raster_state, internal::ShadowDepthSource::kSides));
      recorder.SetGraphicsRoot32BitConstant(
        kRootConstants, constants_srv.get(), 1U);
      const auto first_pair
        = std::uint64_t { job.gpu_batches.at(index).first_pair };
      recorder.ExecuteIndirect(*commands.GetBuffer(),
        { .kind = graphics::CommandRecorder::IndirectCommandKind::kDraw },
        graphics::CommandRecorder::IndirectExecutionDesc {
          .argument_buffer_range = {
            first_pair * sizeof(IndirectDrawCommand),
            std::uint64_t { batch.room } * sizeof(IndirectDrawCommand),
          },
          .command_count
          = graphics::CommandRecorder::IndirectCommandCount { batch.room },
          .count_buffer = observer_ptr<const graphics::Buffer> {
            counts.GetBuffer(),
          },
          .count_buffer_range = {
            std::uint64_t { index } * sizeof(std::uint32_t),
            sizeof(std::uint32_t),
          },
        });
    }
  }

  //! Has the counts of all batches begin at zero.
  auto ResetCounts(graphics::CommandRecorder& recorder, const Job& job,
    const ShaderVisibleIndex constants_srv) const -> void
  {
    static const auto kResetPipeline
      = MakeComputePipeline("ShadowSidesResetCS");
    for (const auto* buffer : { &pairs, &commands, &counts }) {
      TrackFromKnownOrCommon(recorder, *buffer->GetBuffer());
    }
    recorder.RequireResourceState(
      *counts.GetBuffer(), graphics::ResourceStates::kUnorderedAccess);
    recorder.FlushBarriers();
    recorder.SetPipelineState(kResetPipeline);
    BindCompute(recorder, constants_srv);
    recorder.Dispatch(GroupsFor(static_cast<std::uint32_t>(job.batches.size()),
                        kCountsPerGroup),
      1U, 1U);
  }

  auto DrawRounds(graphics::CommandRecorder& recorder, const Job& job,
    const std::span<const Round> rounds,
    const ShaderVisibleIndex constants_srv) const -> void
  {
    for (const auto& round : rounds) {
      FindPairs(recorder, job, round, constants_srv);
      DrawPairs(recorder, job, round, constants_srv);
    }
  }

  //! Records the whole job. Without constants, there is no caster.
  auto RecordJob(graphics::CommandRecorder& recorder, const Job& job,
    const std::span<const ShadowMapWork> work,
    const ShaderVisibleIndex constants_srv) const -> void
  {
    const auto has_casters = constants_srv.IsValid();
    Clear(recorder, job.whole);
    if (has_casters) {
      ResetCounts(recorder, job, constants_srv);
      DrawRounds(recorder, job, job.whole_rounds, constants_srv);
    }
    if (job.moving.empty()) {
      return;
    }
    Copy(recorder, work);
    if (has_casters) {
      RequireDepthWrite(recorder, job.moving);
      DrawRounds(recorder, job, job.moving_rounds, constants_srv);
    }
  }

  static auto BindCompute(graphics::CommandRecorder& recorder,
    const ShaderVisibleIndex constants_srv) -> void
  {
    recorder.SetComputeRoot32BitConstant(kRootConstants, 0U, 0U);
    recorder.SetComputeRoot32BitConstant(
      kRootConstants, constants_srv.get(), 1U);
  }
};

ShadowSidesPass::ShadowSidesPass(
  Renderer& renderer, const std::uint32_t round_pairs)
  : impl_(std::make_unique<Impl>(renderer, round_pairs))
{
}

ShadowSidesPass::~ShadowSidesPass() = default;

auto ShadowSidesPass::OnFrameStart(
  const frame::SequenceNumber sequence, const frame::Slot slot) -> void
{
  for (auto* buffer : {
         &impl_->sides,
         &impl_->lights,
         &impl_->batches,
         &impl_->constants,
       }) {
    buffer->OnFrameStart(sequence, slot);
  }
}

auto ShadowSidesPass::Record(const PreparedViewShadowInput& view,
  const std::span<const ShadowMapWork> work) -> std::optional<Result>
{
  if (work.empty()) {
    return Result {};
  }
  const auto gfx = impl_->renderer.GetGraphics();
  if (gfx == nullptr) {
    return std::nullopt;
  }

  auto job = PlanJob(work);
  auto constants_srv = kInvalidShaderVisibleIndex;
  const auto caster_count = view.prepared_scene != nullptr
    ? occlusion::internal::DrawCountOf(view.prepared_scene->opaque_runs)
    : 0U;
  if (caster_count != 0U) {
    const auto runs = view.prepared_scene->opaque_runs;
    job.whole_rounds = PlanRounds(job.whole, runs, impl_->round_pairs, job);
    job.moving_rounds = PlanRounds(job.moving, runs, impl_->round_pairs, job);
    if (!view.draw_frame_slot.IsValid()) {
      LOG_F(ERROR, "Shadow maps: view {} has casters but no published draws",
        view.view_id.get());
      return std::nullopt;
    }
    constants_srv = impl_->Publish(job, view);
    if (!constants_srv.IsValid()) {
      LOG_F(ERROR, "Shadow maps: no memory for {} pairs of {} maps",
        job.pair_room, work.size());
      return std::nullopt;
    }
  }

  auto recording = gfx->AcquireCommandRecorder(
    gfx->QueueKeyFor(graphics::QueueRole::kGraphics), "ShadowService Sides",
    graphics::SubmissionPolicy::kExplicit);
  if (!recording) {
    return std::nullopt;
  }
  impl_->renderer.GetDiagnosticsService().AttachGpuTimelineCollector(
    *recording);
  AttachMaps(work, *recording, gfx->GetResourceRegistry());
  {
    const graphics::GpuEventScope scope(*recording, gpu_work::kShadowSidesLabel,
      profiling::ProfileGranularity::kTelemetry,
      profiling::ProfileCategory::kPass);
    impl_->RecordJob(*recording, job, work, constants_srv);
    const auto let_read = [&](const graphics::Texture& texture) -> void {
      recording->RequireResourceStateFinal(
        texture, graphics::ResourceStates::kShaderResource);
    };
    ForEachTexture(work | std::views::transform(&ShadowMapWork::map), let_read);
    ForEachTexture(
      work | std::views::transform(&ShadowMapWork::still_map), let_read);
  }
  if (recording.SubmitWithReceipt().outcome
    != graphics::SubmissionOutcome::kSubmitted) {
    return std::nullopt;
  }
  return Result {
    .caster_count = caster_count,
    .round_count = static_cast<std::uint32_t>(
      job.whole_rounds.size() + job.moving_rounds.size()),
  };
}

} // namespace oxygen::vortex::shadows
