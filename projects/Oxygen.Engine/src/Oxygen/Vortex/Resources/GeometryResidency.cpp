//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <list>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/ScopeGuard.h>
#include <Oxygen/Content/EvictionEvents.h>
#include <Oxygen/Content/IAssetLoader.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Data/Vertex.h>
#include <Oxygen/Graphics/Common/Buffer.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Nexus/IndexPool.h>
#include <Oxygen/Vortex/RendererTag.h>
#include <Oxygen/Vortex/Resources/GeometryResidency.h>
#include <Oxygen/Vortex/Resources/ResidencyStats.h>
#include <Oxygen/Vortex/Resources/ResidentMeshes.h>
#include <Oxygen/Vortex/ScenePrep/GeometryRef.h>
#include <Oxygen/Vortex/ScenePrep/Handles.h>
#include <Oxygen/Vortex/Upload/StagingProvider.h>
#include <Oxygen/Vortex/Upload/Types.h>
#include <Oxygen/Vortex/Upload/UploadCoordinator.h>
#include <Oxygen/Vortex/Upload/UploadHelpers.h>
#include <Oxygen/Vortex/Upload/UploadPolicy.h>
#include <Oxygen/Vortex/Upload/UploadTicket.h>

#ifdef OXYGEN_WITH_TRACY
#  include <Oxygen/Profiling/CpuProfileScope.h>
#  include <Oxygen/Profiling/ProfileScope.h>
#endif

namespace oxygen::vortex::resources {

namespace {

  constexpr auto kIndexBytes = std::uint32_t { sizeof(std::uint32_t) };
  constexpr auto kVertexBytes = std::uint32_t { sizeof(data::Vertex) };

  [[nodiscard]] auto IsFinite(const data::Vertex& vertex) -> bool
  {
    const auto values = std::array {
      vertex.position.x,
      vertex.position.y,
      vertex.position.z,
      vertex.normal.x,
      vertex.normal.y,
      vertex.normal.z,
      vertex.texcoord.x,
      vertex.texcoord.y,
      vertex.texcoord1.x,
      vertex.texcoord1.y,
    };
    return std::ranges::all_of(
      values, [](const float value) -> bool { return std::isfinite(value); });
  }

  //! Why `mesh` cannot be drawn. The mesh itself has checked already that each
  //! index names a vertex of its view.
  [[nodiscard]] auto FindFault(const data::Mesh& mesh)
    -> std::optional<std::string>
  {
    const auto vertices = mesh.Vertices();
    if (vertices.empty()) {
      return "it has no vertices";
    }
    const auto bad = std::ranges::find_if_not(vertices, IsFinite);
    if (bad != vertices.end()) {
      return "its vertex " + std::to_string(bad - vertices.begin())
        + " has a position, a normal or a texture coordinate that is no finite "
          "number";
    }
    constexpr auto kTriangleIndices = 3U;
    if (mesh.IndexBuffer().Count() % kTriangleIndices != 0U) {
      return "its indices are no whole number of triangles";
    }
    return std::nullopt;
  }

  //! Whether `known` and `mesh` are the same object, also when it is gone and
  //! another one has taken its address.
  [[nodiscard]] auto IsSameMesh(const std::weak_ptr<const data::Mesh>& known,
    const std::shared_ptr<const data::Mesh>& mesh) noexcept -> bool
  {
    return !known.owner_before(mesh) && !mesh.owner_before(known);
  }

} // namespace

//=== GeometryResidency::Impl ===============================================//

class GeometryResidency::Impl {
public:
  Impl(observer_ptr<Graphics> gfx,
    observer_ptr<upload::UploadCoordinator> uploader,
    observer_ptr<upload::StagingProvider> provider,
    observer_ptr<content::IAssetLoader> asset_loader, Limits limits);

  ~Impl();

  OXYGEN_MAKE_NON_COPYABLE(Impl)
  OXYGEN_MAKE_NON_MOVABLE(Impl)

  auto OnFrameStart(frame::Slot slot) -> void;
  auto GetOrAllocate(const sceneprep::GeometryRef& geometry)
    -> sceneprep::GeometryHandle;
  [[nodiscard]] auto IsReady(const sceneprep::GeometryRef& geometry) const
    -> bool;
  auto EnsureFrameResources() -> void;
  [[nodiscard]] auto GetStats() const -> ResidencyStats;
  [[nodiscard]] auto Meshes() const noexcept -> const ResidentMeshes&
  {
    return meshes_;
  }
  [[nodiscard]] auto PendingTickets() const
    -> std::vector<upload::UploadTicket>;

private:
  using IndexPool = nexus::IndexPool<bindless::HeapIndex>;
  using State = ResidentMesh::State;

  struct CallbackGate {
    std::mutex mutex;
    bool alive { true };
  };

  //! One of the two buffers of a mesh, and how much of it was sent.
  struct Stream {
    std::shared_ptr<graphics::Buffer> buffer;
    ShaderVisibleIndex srv { kInvalidShaderVisibleIndex };
    std::uint64_t size { 0U };
    std::uint64_t sent { 0U };
  };

  //! The work on one mesh. What others see of it is in `meshes_`.
  struct Entry {
    sceneprep::GeometryHandle handle;
    data::AssetKey asset_key;
    data::LodIndex lod;
    std::weak_ptr<const data::Mesh> mesh;
    //! Held only as long as it is sent: the asset loader never evicts an asset
    //! that somebody holds.
    std::shared_ptr<const data::Mesh> source;
    Stream vertices;
    Stream indices;
    //! Goes up when all is sent anew, so that older pieces no longer count.
    std::uint32_t attempt { 0U };
    //! The pieces of this attempt that are still on their way.
    std::uint32_t open_pieces { 0U };
    //! The frame in which sending failed last. It is not tried twice in one.
    frame::SequenceNumber failed_frame { 0U };
    bool given_up { false };
  };

  struct Piece {
    sceneprep::GeometryHandle handle;
    std::uint32_t attempt { 0U };
    upload::UploadTicket ticket;
  };

  enum class Sent : std::uint8_t {
    kAll,
    kUpToLimit,
    kFailed,
  };

  [[nodiscard]] static auto ToPoolHandle(sceneprep::GeometryHandle handle)
    -> IndexPool::Handle
  {
    return {
      .index = bindless::HeapIndex { handle.get() },
      .generation = handle.GenerationValue(),
    };
  }
  [[nodiscard]] auto FindEntry(sceneprep::GeometryHandle handle) -> Entry*;

  //! Starts to send `mesh`, in place of what the entry had.
  auto Begin(Entry& entry, const std::shared_ptr<const data::Mesh>& mesh)
    -> void;
  auto Fail(Entry& entry, const std::string& why) -> void;
  auto CreateBuffers(Entry& entry) -> bool;
  auto Send(Entry& entry) -> Sent;
  auto SendPiece(Entry& entry, Stream& stream, std::uint64_t size,
    const upload::UploadRequest& request) -> bool;
  auto ShowArrived() -> void;

  //! Reads what the loader has given up since the last frame.
  auto TakeNotices() -> void;
  //! Has `entry` leave when nobody needs it any more.
  auto GiveUp(Entry& entry) noexcept -> void;
  auto EvictUnneeded() -> void;
  auto Evict(Entry& entry) -> void;
  auto RetireBuffers(Entry& entry) -> void;

  observer_ptr<Graphics> gfx_;
  observer_ptr<upload::UploadCoordinator> uploader_;
  observer_ptr<upload::StagingProvider> staging_;
  observer_ptr<content::IAssetLoader> loader_;
  Limits limits_;

  std::shared_ptr<CallbackGate> callback_gate_;
  std::mutex notices_mutex_;
  std::vector<data::AssetKey> notices_;
  content::IAssetLoader::EvictionSubscription eviction_subscription_;

  IndexPool indices_;
  //! By the index of the handle.
  std::vector<Entry> entries_;
  std::unordered_map<data::AssetKey,
    std::unordered_map<data::LodIndex, sceneprep::GeometryHandle>>
    assets_;
  ResidentMeshes meshes_;

  //! Those that are not sent in full yet, in the order of asking.
  std::list<sceneprep::GeometryHandle> sending_;
  std::list<Piece> pieces_;
  frame::SequenceNumber frame_ { frame::kFirstSequenceNumber };
  std::size_t frame_bytes_ { 0U };
  std::uint64_t sent_bytes_ { 0U };
  bool sending_fails_ { false };

  //! Those that leave when nobody needs them, each once. It has room for all
  //! entries, so to give one up needs no memory.
  std::vector<sceneprep::GeometryHandle> given_up_;
  std::size_t next_given_up_ { 0U };
};

GeometryResidency::Impl::Impl(const observer_ptr<Graphics> gfx,
  const observer_ptr<upload::UploadCoordinator> uploader,
  const observer_ptr<upload::StagingProvider> provider,
  const observer_ptr<content::IAssetLoader> asset_loader, const Limits limits)
  : gfx_(gfx)
  , uploader_(uploader)
  , staging_(provider)
  , loader_(asset_loader)
  , limits_(limits)
{
  CHECK_NOTNULL_F(gfx_, "Graphics cannot be null");
  CHECK_NOTNULL_F(uploader_, "UploadCoordinator cannot be null");
  CHECK_NOTNULL_F(staging_, "StagingProvider cannot be null");
  CHECK_NOTNULL_F(loader_, "IAssetLoader cannot be null");
  CHECK_GE_F(limits_.max_upload_bytes_per_frame, kIndexBytes);
  CHECK_GT_F(limits_.max_completion_visits_per_frame, 0U);
  CHECK_GT_F(limits_.max_eviction_visits_per_frame, 0U);

  callback_gate_ = std::make_shared<CallbackGate>();
  eviction_subscription_ = loader_->SubscribeResourceEvictions(
    data::GeometryAsset::ClassTypeId(),
    [gate = callback_gate_, this](const content::EvictionEvent& event) -> void {
      const std::scoped_lock lock(gate->mutex);
      if (!gate->alive || !event.asset_key.has_value()) {
        return;
      }
      LOG_F(2, "Eviction of geometry {} (reason={})",
        data::to_string(*event.asset_key), event.reason);
      const std::scoped_lock notices_lock(notices_mutex_);
      notices_.push_back(*event.asset_key);
    });
}

GeometryResidency::Impl::~Impl()
{
  {
    const std::scoped_lock lock(callback_gate_->mutex);
    callback_gate_->alive = false;
  }
  LOG_F(INFO, "Meshes: {}", to_string(GetStats()));
  for (auto& entry : entries_) {
    RetireBuffers(entry);
  }
}

auto GeometryResidency::Impl::GetStats() const -> ResidencyStats
{
  const auto telemetry = indices_.GetTelemetrySnapshot();
  auto stats = ResidencyStats {
    .most = entries_.size(),
    .added = telemetry.allocate_calls,
    .evicted = telemetry.release_calls,
    .sent_bytes = sent_bytes_,
  };
  for (const auto& entry : entries_) {
    const auto mesh = meshes_.Find(entry.handle);
    if (mesh == nullptr) {
      continue;
    }
    switch (mesh->state) {
    case State::kComing:
      ++stats.coming;
      break;
    case State::kReady:
      ++stats.ready;
      break;
    case State::kFailed:
      ++stats.failed;
      break;
    }
    for (const auto* stream : { &entry.vertices, &entry.indices }) {
      if (stream->buffer != nullptr) {
        stats.bytes += stream->buffer->GetSize();
      }
    }
  }
  return stats;
}

auto GeometryResidency::Impl::OnFrameStart(const frame::Slot slot) -> void
{
  indices_.OnBeginFrame(slot);
  ++frame_;
  frame_bytes_ = 0U;
  TakeNotices();
  EvictUnneeded();
  ShowArrived();
}

auto GeometryResidency::Impl::FindEntry(const sceneprep::GeometryHandle handle)
  -> Entry*
{
  if (meshes_.Find(handle) == nullptr) {
    return nullptr;
  }
  return &entries_.at(handle.get());
}

auto GeometryResidency::Impl::GetOrAllocate(
  const sceneprep::GeometryRef& geometry) -> sceneprep::GeometryHandle
{
  if (!geometry.IsValid()) {
    LOG_F(ERROR, "Somebody asked for a mesh of geometry {} that is null",
      data::to_string(geometry.asset_key));
    DCHECK_F(false, "a mesh that is asked for cannot be null");
    return sceneprep::kInvalidGeometryHandle;
  }

  const auto asset = assets_.try_emplace(geometry.asset_key).first;
  auto& lods = asset->second;
  if (const auto known = lods.find(geometry.lod_index); known != lods.end()) {
    auto& entry = entries_.at(known->second.get());
    if (!IsSameMesh(entry.mesh, geometry.mesh)) {
      Begin(entry, geometry.mesh);
    }
    return entry.handle;
  }

  const auto pool_handle = indices_.Allocate();
  const auto handle = sceneprep::GeometryHandle {
    sceneprep::GeometryHandle::Index { pool_handle.index.get() },
    pool_handle.generation,
  };
  auto added = false;
  const ScopeGuard undo([&] noexcept -> void {
    if (!added) {
      lods.erase(geometry.lod_index);
      if (lods.empty()) {
        assets_.erase(asset);
      }
      indices_.ReleaseNow(pool_handle);
    }
  });
  lods.emplace(geometry.lod_index, handle);
  if (entries_.size() < indices_.IndexCount()) {
    entries_.resize(indices_.IndexCount());
  }
  given_up_.reserve(entries_.capacity());
  auto entry = Entry {
    .handle = handle,
    .asset_key = geometry.asset_key,
    .lod = geometry.lod_index,
  };
  meshes_.Add(handle);
  added = true;
  auto& place = entries_.at(handle.get());
  place = std::move(entry);
  if (!loader_->HasGeometryAsset(geometry.asset_key)) {
    // It will never say that it gives it up.
    GiveUp(place);
  }
  Begin(place, geometry.mesh);
  return handle;
}

auto GeometryResidency::Impl::IsReady(
  const sceneprep::GeometryRef& geometry) const -> bool
{
  const auto asset = assets_.find(geometry.asset_key);
  if (!geometry.IsValid() || asset == assets_.end()) {
    return false;
  }
  const auto known = asset->second.find(geometry.lod_index);
  if (known == asset->second.end()) {
    return false;
  }
  return IsSameMesh(entries_.at(known->second.get()).mesh, geometry.mesh)
    && meshes_.Find(known->second)->state == State::kReady;
}

auto GeometryResidency::Impl::Begin(
  Entry& entry, const std::shared_ptr<const data::Mesh>& mesh) -> void
{
  // Frames on their way may still read what the entry had.
  RetireBuffers(entry);
  if (meshes_.Find(entry.handle)->state != State::kComing) {
    meshes_.Set(entry.handle, { .state = State::kComing });
  }
  ++entry.attempt;
  entry.open_pieces = 0U;
  entry.failed_frame = frame::SequenceNumber { 0U };
  entry.vertices = {};
  entry.indices = {};
  entry.source.reset();
  // Set last: when something fails before, the next one who asks starts anew.
  entry.mesh.reset();

  if (const auto fault = FindFault(*mesh)) {
    Fail(entry, *fault);
    entry.mesh = mesh;
    return;
  }
  if (!std::ranges::contains(sending_, entry.handle)) {
    sending_.push_back(entry.handle);
  }
  entry.vertices.size = mesh->Vertices().size_bytes();
  entry.indices.size
    = std::uint64_t { mesh->IndexBuffer().Count() } * kIndexBytes;
  entry.source = mesh;
  entry.mesh = mesh;
}

auto GeometryResidency::Impl::Fail(Entry& entry, const std::string& why) -> void
{
  LOG_F(ERROR, "LOD {} of geometry {} is not drawn: {}", entry.lod,
    data::to_string(entry.asset_key), why);
  RetireBuffers(entry);
  entry.source.reset();
  meshes_.Set(entry.handle, { .state = State::kFailed });
}

//=== Sending ===============================================================//

auto GeometryResidency::Impl::EnsureFrameResources() -> void
{
  for (auto next = sending_.begin(); next != sending_.end();) {
    auto* const entry = FindEntry(*next);
    if (entry == nullptr || entry->source == nullptr) {
      next = sending_.erase(next);
      continue;
    }
    if (entry->failed_frame == frame_) {
      ++next;
      continue;
    }
    switch (Send(*entry)) {
    case Sent::kAll:
      next = sending_.erase(next);
      break;
    case Sent::kUpToLimit:
      return;
    case Sent::kFailed:
      entry->failed_frame = frame_;
      ++next;
      break;
    }
  }
}

auto GeometryResidency::Impl::CreateBuffers(Entry& entry) -> bool
{
  const auto create = [&](Stream& stream, const std::uint32_t stride,
                        const char* const label) -> bool {
    if (stream.buffer != nullptr || stream.size == 0U) {
      return true;
    }
    auto created = upload::internal::CreateBufferAndSrv(*gfx_,
      {
        .size_bytes = stream.size,
        .stride = stride,
        .debug_label = label,
      });
    if (!created) {
      return false;
    }
    stream.buffer = std::move(created->buffer);
    stream.srv = created->srv;
    return true;
  };
  return create(entry.vertices, kVertexBytes, "VertexBuffer")
    && create(entry.indices, kIndexBytes, "IndexBuffer");
}

auto GeometryResidency::Impl::Send(Entry& entry) -> Sent
{
  if (!CreateBuffers(entry)) {
    Fail(entry,
      "the graphics card has no buffers of "
        + std::to_string(entry.vertices.size) + " and "
        + std::to_string(entry.indices.size) + " bytes for it");
    // It is out of the way, and not tried again.
    return Sent::kAll;
  }

  const auto& mesh = *entry.source;
  const auto indices = mesh.IndexBuffer();
  const auto vertex_bytes = std::as_bytes(mesh.Vertices());
  for (auto* const stream : { &entry.vertices, &entry.indices }) {
    while (stream->sent < stream->size) {
      constexpr auto kMaxPieceBytes
        = upload::UploadPolicy::Batching::kMaxBytesPerCommandList;
      const auto room
        = std::uint64_t { limits_.max_upload_bytes_per_frame - frame_bytes_ };
      auto size = (std::min)({
        stream->size - stream->sent,
        room,
        std::uint64_t { kMaxPieceBytes },
      });
      size -= size % kIndexBytes;
      if (size == 0U) {
        return Sent::kUpToLimit;
      }

      auto request = upload::UploadRequest {
        .kind = upload::UploadKind::kBuffer,
        .debug_name = stream == &entry.vertices ? "Vertices" : "Indices",
        .desc = upload::UploadBufferDesc {
          .dst = stream->buffer,
          .size_bytes = size,
          .dst_offset = stream->sent,
        },
        .subresources = {},
        .data = upload::UploadDataView {},
      };
      if (stream == &entry.vertices) {
        request.data = upload::UploadDataView {
          vertex_bytes.subspan(stream->sent, size),
        };
      } else {
        // Shaders read 32 bits for each index, whatever the mesh has.
        request.data = upload::UploadProducer {
          [indices, first = stream->sent / kIndexBytes](
            const std::span<std::byte> out) -> bool {
            for (std::size_t i = 0U; i < out.size() / kIndexBytes; ++i) {
              const auto value = indices.At(first + i);
              std::memcpy(out.subspan(i * kIndexBytes, kIndexBytes).data(),
                &value, kIndexBytes);
            }
            return true;
          },
        };
      }
      if (!SendPiece(entry, *stream, size, request)) {
        return Sent::kFailed;
      }
    }
  }
  return Sent::kAll;
}

auto GeometryResidency::Impl::SendPiece(Entry& entry, Stream& stream,
  const std::uint64_t size, const upload::UploadRequest& request) -> bool
{
  const auto ticket = uploader_->Submit(request, *staging_);
  if (!ticket) {
    if (!sending_fails_) {
      const std::error_code error = ticket.error();
      LOG_F(ERROR,
        "Meshes cannot be sent to the GPU, and are tried again in each frame: "
        "{}",
        error.message());
      sending_fails_ = true;
    }
    return false;
  }
  if (sending_fails_) {
    LOG_F(INFO, "Meshes can be sent to the GPU again");
    sending_fails_ = false;
  }
  pieces_.push_back({
    .handle = entry.handle,
    .attempt = entry.attempt,
    .ticket = *ticket,
  });
  ++entry.open_pieces;
  stream.sent += size;
  frame_bytes_ += size;
  sent_bytes_ += size;
  return true;
}

auto GeometryResidency::Impl::ShowArrived() -> void
{
#ifdef OXYGEN_WITH_TRACY
  static const profiling::CpuProfileScopeDesc kScope { .label
    = "Vortex.Geometry.ShowArrived",
    .category = profiling::ProfileCategory::kUpload };
  const profiling::CpuProfileScope profile(kScope);
#endif
  const auto visits
    = (std::min)(pieces_.size(), limits_.max_completion_visits_per_frame);
  for (std::size_t visit = 0U; visit < visits; ++visit) {
    const auto piece = pieces_.begin();
    auto* const entry = FindEntry(piece->handle);
    if (entry == nullptr || entry->attempt != piece->attempt
      || entry->source == nullptr) {
      pieces_.erase(piece);
      continue;
    }
    const auto result = piece->ticket.TryGetResult();
    if (!result) {
      pieces_.splice(pieces_.end(), pieces_, piece);
      continue;
    }
    if (!result->success) {
      LOG_F(WARNING, "A piece of geometry {} did not arrive: it is sent again",
        data::to_string(entry->asset_key));
      if (!std::ranges::contains(sending_, entry->handle)) {
        sending_.push_back(entry->handle);
      }
      ++entry->attempt;
      entry->open_pieces = 0U;
      entry->vertices.sent = 0U;
      entry->indices.sent = 0U;
      pieces_.erase(piece);
      continue;
    }
    pieces_.erase(piece);
    --entry->open_pieces;
    if (entry->open_pieces == 0U && entry->vertices.sent == entry->vertices.size
      && entry->indices.sent == entry->indices.size) {
      entry->source.reset();
      meshes_.Set(entry->handle,
        {
          .vertices = entry->vertices.srv,
          .indices = entry->indices.srv,
          .state = State::kReady,
        });
    }
  }
}

//=== Eviction ==============================================================//

auto GeometryResidency::Impl::GiveUp(Entry& entry) noexcept -> void
{
  if (!entry.given_up) {
    given_up_.push_back(entry.handle);
    entry.given_up = true;
  }
}

auto GeometryResidency::Impl::TakeNotices() -> void
{
  auto notices = std::vector<data::AssetKey> {};
  {
    const std::scoped_lock lock(notices_mutex_);
    notices.swap(notices_);
  }
  for (const auto& key : notices) {
    if (const auto asset = assets_.find(key); asset != assets_.end()) {
      for (const auto& [lod, handle] : asset->second) {
        GiveUp(entries_.at(handle.get()));
      }
    }
  }
}

/*!
 Visits a limited number in each frame, one after the other in a circle.
*/
auto GeometryResidency::Impl::EvictUnneeded() -> void
{
#ifdef OXYGEN_WITH_TRACY
  static const profiling::CpuProfileScopeDesc kScope { .label
    = "Vortex.Geometry.EvictUnneeded",
    .category = profiling::ProfileCategory::kUpload };
  const profiling::CpuProfileScope profile(kScope);
#endif
  const auto visits
    = (std::min)(given_up_.size(), limits_.max_eviction_visits_per_frame);
  for (std::size_t visit = 0U; visit < visits; ++visit) {
    if (next_given_up_ >= given_up_.size()) {
      next_given_up_ = 0U;
    }
    auto& entry = entries_.at(given_up_.at(next_given_up_).get());
    const auto is_loaded = loader_->HasGeometryAsset(entry.asset_key);
    const auto is_held = entry.source != nullptr ? entry.source.use_count() > 1
                                                 : !entry.mesh.expired();
    if (is_held && !is_loaded) {
      ++next_given_up_;
      continue;
    }
    if (is_loaded) {
      // It was loaded again, and the loader says when it gives it up.
      entry.given_up = false;
    } else {
      Evict(entry);
    }
    given_up_.at(next_given_up_) = given_up_.back();
    given_up_.pop_back();
  }
}

/*!
 When this fails, `entry` is still there, and can be evicted later.
*/
auto GeometryResidency::Impl::Evict(Entry& entry) -> void
{
  RetireBuffers(entry);
  LOG_F(2, "Evicted LOD {} of geometry {}", entry.lod,
    data::to_string(entry.asset_key));
  const auto asset = assets_.find(entry.asset_key);
  asset->second.erase(entry.lod);
  if (asset->second.empty()) {
    assets_.erase(asset);
  }
  meshes_.Remove(entry.handle);
  indices_.Release(ToPoolHandle(entry.handle));
  entry = {};
}

//! Frames on their way may still read the buffers. They go with their
//! descriptors, when these frames are complete.
auto GeometryResidency::Impl::RetireBuffers(Entry& entry) -> void
{
  gfx_->RetireResource(entry.vertices.buffer);
  gfx_->RetireResource(entry.indices.buffer);
}

auto GeometryResidency::Impl::PendingTickets() const
  -> std::vector<upload::UploadTicket>
{
  auto tickets = std::vector<upload::UploadTicket> {};
  for (const auto& piece : pieces_) {
    const auto handle = piece.handle;
    if (meshes_.Find(handle) != nullptr
      && entries_.at(handle.get()).attempt == piece.attempt) {
      tickets.push_back(piece.ticket);
    }
  }
  return tickets;
}

//=== GeometryResidency =====================================================//

GeometryResidency::GeometryResidency(const observer_ptr<Graphics> gfx,
  const observer_ptr<upload::UploadCoordinator> uploader,
  const observer_ptr<upload::StagingProvider> provider,
  const observer_ptr<content::IAssetLoader> asset_loader)
  : GeometryResidency(gfx, uploader, provider, asset_loader, Limits {})
{
}

GeometryResidency::GeometryResidency(const observer_ptr<Graphics> gfx,
  const observer_ptr<upload::UploadCoordinator> uploader,
  const observer_ptr<upload::StagingProvider> provider,
  const observer_ptr<content::IAssetLoader> asset_loader, const Limits limits)
  : impl_(std::make_unique<Impl>(gfx, uploader, provider, asset_loader, limits))
{
}

GeometryResidency::~GeometryResidency() = default;

auto GeometryResidency::OnFrameStart(
  const RendererTag /*tag*/, const frame::Slot slot) -> void
{
  impl_->OnFrameStart(slot);
}

auto GeometryResidency::GetOrAllocate(const sceneprep::GeometryRef& geometry)
  -> sceneprep::GeometryHandle
{
  return impl_->GetOrAllocate(geometry);
}

auto GeometryResidency::IsReady(const sceneprep::GeometryRef& geometry) const
  -> bool
{
  return impl_->IsReady(geometry);
}

auto GeometryResidency::EnsureFrameResources() -> void
{
  impl_->EnsureFrameResources();
}

auto GeometryResidency::Meshes() const noexcept -> const ResidentMeshes&
{
  return impl_->Meshes();
}

auto GeometryResidency::GetStats() const -> ResidencyStats
{
  return impl_->GetStats();
}

auto GeometryResidency::GetPendingUploadCount() const -> std::size_t
{
  return impl_->PendingTickets().size();
}

auto GeometryResidency::GetPendingUploadTickets() const
  -> std::vector<upload::UploadTicket>
{
  return impl_->PendingTickets();
}

} // namespace oxygen::vortex::resources
