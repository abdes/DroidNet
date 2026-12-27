//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <tuple>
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
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowRequest.h>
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
  using internal::SharedShadowBacking;
  using occlusion::internal::IndirectDrawCommand;
  using vortex::internal::MeshRasterState;
  using vortex::internal::RasterStateOf;

  constexpr auto kRootConstants
    = static_cast<std::uint32_t>(bindless_d3d12::RootParam::kRootConstants);
  //! Threads of a group of `ShadowSidesFindCS`, one for each caster.
  constexpr auto kCastersPerGroup = 64U;
  //! Threads of a group of `ShadowSidesResetCS`, one for each batch.
  constexpr auto kCountsPerGroup = 64U;

  constexpr auto GroupsFor(const std::uint32_t count, const std::uint32_t size)
    -> std::uint32_t
  {
    return (count / size) + (count % size != 0U ? 1U : 0U);
  }

  //! Consecutive casters that share one pipeline.
  struct CasterBin {
    MeshRasterState raster_state;
    std::uint32_t first { 0U };
    std::uint32_t count { 0U };
  };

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

  //! All that the GPU gets for one job, and the commands that go with it.
  struct Job {
    std::vector<ShadowSide> sides;
    std::vector<ShadowSideLight> lights;
    std::vector<ShadowSideCaster> casters;
    std::vector<ShadowSideBatch> gpu_batches;
    std::vector<Batch> batches; //!< As many as `gpu_batches`.
    std::vector<Round> rounds;
    //! Pairs that the largest round needs.
    std::uint32_t pair_room { 0U };
  };

  auto SideCount(const ShadowMapVersion& map) -> std::uint32_t
  {
    return map.slot->backing->cube ? kCubeLocalShadowFaceCount : 1U;
  }

  //! Adds the sides of `map`, as its content describes them.
  auto AddMap(const ShadowMapVersion& map, Job& job) -> void
  {
    const auto& content = map.content;
    const auto side_count = SideCount(map);
    const auto reach = content.position_and_inverse_range;
    job.lights.push_back({
      .reach = glm::vec4 { glm::vec3 { reach }, 1.0F / reach.w },
      .first_side = static_cast<std::uint32_t>(job.sides.size()),
      .side_count = side_count,
    });
    for (auto side = 0U; side < side_count; ++side) {
      job.sides.push_back({
        .light_view_projection = content.matrices.at(side),
        .shadow_bias_parameters = content.bias,
        .light_direction_to_source = content.direction,
        .light_position_and_inv_range = reach,
        .layer = (map.slot->offset * side_count) + side,
      });
    }
  }

  //! Puts casters with the same pipeline together.
  auto BinCasters(const PreparedSceneFrame& scene, Job& job)
    -> std::vector<CasterBin>
  {
    auto candidates = internal::CollectShadowCasters(scene);
    std::ranges::stable_sort(
      candidates, {}, [](const DrawWithState& caster) -> auto {
        const auto state = RasterStateOf(caster.state);
        return std::tuple { state.alpha_test, state.double_sided,
          state.reverse_winding };
      });
    const auto draws = scene.GetDrawMetadata();
    auto bins = std::vector<CasterBin> {};
    job.casters.reserve(candidates.size());
    for (const auto& caster : candidates) {
      const auto raster_state = RasterStateOf(caster.state);
      if (bins.empty() || bins.back().raster_state != raster_state) {
        bins.push_back({
          .raster_state = raster_state,
          .first = static_cast<std::uint32_t>(job.casters.size()),
        });
      }
      ++bins.back().count;
      const auto& draw = draws[caster.draw_index];
      job.casters.push_back({
        .draw_index = caster.draw_index,
        .vertex_count
        = draw.is_indexed != 0U ? draw.index_count : draw.vertex_count,
        .instance_count = (std::max)(draw.instance_count, 1U),
      });
    }
    return bins;
  }

  //! Cuts the work into rounds that have room for all pairs that can be.
  /*!
   A light can give at most one pair for each caster and side, so nothing is
   ever left out. A light that alone needs more than `round_pairs` has a round
   for itself, and the buffer is as large as that round needs.
  */
  auto PlanRounds(const std::span<const std::shared_ptr<ShadowMapVersion>> maps,
    const std::span<const CasterBin> bins, const std::uint32_t round_pairs,
    Job& job) -> void
  {
    const auto caster_count = static_cast<std::uint32_t>(job.casters.size());
    auto used = 0U; // pairs of this round
    auto left = 0U;
    auto first = std::size_t { 0U };
    while (first < maps.size()) {
      const auto& backing = maps[first]->slot->backing;
      const auto side_count = SideCount(*maps[first]);
      const auto light_room = side_count * caster_count;
      if (light_room > left) {
        job.rounds.push_back({
          .first_batch = static_cast<std::uint32_t>(job.batches.size()),
        });
        used = 0U;
        left = (std::max)(round_pairs, light_room);
      }
      // This light, and those after it in the same texture that still fit.
      const auto fitting = left / light_room;
      auto light_count = 1U;
      while (light_count < fitting && first + light_count < maps.size()
        && maps[first + light_count]->slot->backing == backing) {
        ++light_count;
      }
      for (const auto& bin : bins) {
        const auto room = light_count * side_count * bin.count;
        job.gpu_batches.push_back({
          .first_caster = bin.first,
          .caster_count = bin.count,
          .first_light = static_cast<std::uint32_t>(first),
          .first_pair = used,
          .count_index = static_cast<std::uint32_t>(job.batches.size()),
        });
        job.batches.push_back({
          .backing = observer_ptr<const SharedShadowBacking> { backing.get() },
          .raster_state = bin.raster_state,
          .light_count = light_count,
          .room = room,
        });
        ++job.rounds.back().batch_count;
        used += room;
      }
      left -= light_count * light_room;
      job.pair_room = (std::max)(job.pair_room, used);
      first += light_count;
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
    , casters(MakeUpload(sizeof(ShadowSideCaster), "ShadowSides.Casters"))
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
  upload::TransientStructuredBuffer casters;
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
  auto Publish(const Job& job, const ShaderVisibleIndex draw_frame_slot)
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
      .draw_frame_slot = draw_frame_slot,
      .casters_srv = Upload(casters, job.casters),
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
        inputs.casters_srv,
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

  //! Clears all layers of the maps, and nothing else in their textures.
  static auto Clear(graphics::CommandRecorder& recorder,
    const std::span<const std::shared_ptr<ShadowMapVersion>> maps) -> void
  {
    for (const auto& map : maps) {
      recorder.RequireResourceState(
        *map->slot->backing->texture, graphics::ResourceStates::kDepthWrite);
    }
    recorder.FlushBarriers();
    for (const auto& map : maps) {
      const auto& backing = *map->slot->backing;
      recorder.ClearDepthStencilView(*backing.texture,
        backing.map_dsvs.at(map->slot->offset), graphics::ClearFlags::kDepth,
        0.0F, 0U);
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
        GroupsFor(job.gpu_batches.at(index).caster_count, kCastersPerGroup),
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

  //! Records the whole job.
  auto RecordJob(graphics::CommandRecorder& recorder, const Job& job,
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
    for (const auto& round : job.rounds) {
      FindPairs(recorder, job, round, constants_srv);
      DrawPairs(recorder, job, round, constants_srv);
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
         &impl_->casters,
         &impl_->batches,
         &impl_->constants,
       }) {
    buffer->OnFrameStart(sequence, slot);
  }
}

auto ShadowSidesPass::Record(const PreparedViewShadowInput& view,
  const std::span<const std::shared_ptr<ShadowMapVersion>> maps)
  -> std::optional<Result>
{
  if (maps.empty()) {
    return Result {};
  }
  const auto gfx = impl_->renderer.GetGraphics();
  if (gfx == nullptr) {
    return std::nullopt;
  }

  // Maps in one texture are drawn together.
  auto ordered = std::vector(maps.begin(), maps.end());
  std::ranges::stable_sort(ordered, {},
    [](const auto& map) -> const void* { return map->slot->backing.get(); });
  auto job = Job {};
  for (const auto& map : ordered) {
    AddMap(*map, job);
  }
  auto constants_srv = kInvalidShaderVisibleIndex;
  if (view.prepared_scene != nullptr) {
    const auto bins = BinCasters(*view.prepared_scene, job);
    if (!bins.empty()) {
      PlanRounds(ordered, bins, impl_->round_pairs, job);
    }
  }
  if (!job.casters.empty()) {
    if (!view.draw_frame_slot.IsValid()) {
      LOG_F(ERROR, "Shadow maps: view {} has casters but no published draws",
        view.view_id.get());
      return std::nullopt;
    }
    constants_srv = impl_->Publish(job, view.draw_frame_slot);
    if (!constants_srv.IsValid()) {
      LOG_F(ERROR, "Shadow maps: no memory for {} pairs of {} maps",
        job.pair_room, maps.size());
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
  for (const auto& map : ordered) {
    internal::AttachShadowUse(map, internal::ShadowUseMode::kWrite, *recording,
      gfx->GetResourceRegistry());
  }
  {
    const graphics::GpuEventScope scope(*recording, gpu_work::kShadowSidesLabel,
      profiling::ProfileGranularity::kTelemetry,
      profiling::ProfileCategory::kPass);
    Impl::Clear(*recording, ordered);
    if (constants_srv.IsValid()) {
      impl_->RecordJob(*recording, job, constants_srv);
    }
    for (const auto& map : ordered) {
      recording->RequireResourceStateFinal(*map->slot->backing->texture,
        graphics::ResourceStates::kShaderResource);
    }
  }
  if (recording.SubmitWithReceipt().outcome
    != graphics::SubmissionOutcome::kSubmitted) {
    return std::nullopt;
  }
  return Result {
    .side_count = static_cast<std::uint32_t>(job.sides.size()),
    .caster_count = static_cast<std::uint32_t>(job.casters.size()),
    .round_count = static_cast<std::uint32_t>(job.rounds.size()),
  };
}

} // namespace oxygen::vortex::shadows
