//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <string>
#include <utility>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Graphics/Common/Buffer.h>
#include <Oxygen/Graphics/Common/CommandRecorder.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Graphics/Common/Types/ResourceStates.h>
#include <Oxygen/Vortex/Upload/PersistentStructuredBuffer.h>
#include <Oxygen/Vortex/Upload/UploadHelpers.h>

namespace oxygen::vortex::upload {

namespace {

  auto Track(
    graphics::CommandRecorder& recorder, const graphics::Buffer& buffer) -> void
  {
    if (!recorder.IsResourceTracked(buffer)
      && !recorder.AdoptKnownResourceState(buffer)) {
      recorder.BeginTrackingResourceState(
        buffer, graphics::ResourceStates::kCommon);
    }
  }

} // namespace

PersistentBuffer::PersistentBuffer(const observer_ptr<Graphics> gfx,
  std::string name, const std::uint32_t stride,
  const bindless::DomainToken domain)
  : gfx_(gfx)
  , name_(std::move(name))
  , stride_(stride)
  , domain_(domain)
{
  CHECK_NOTNULL_F(gfx_, "Graphics cannot be null");
}

PersistentBuffer::~PersistentBuffer()
{
  Retire(larger_);
  Retire(current_);
}

auto PersistentBuffer::Reserve(const std::uint32_t rows) -> bool
{
  if (rows <= Target().capacity) {
    return true;
  }
  // Half as much again, so that a few more rows do not make it grow each time.
  const auto capacity = rows + (rows / 2U);
  auto created = internal::CreateBufferAndSrv(*gfx_,
    {
      .size_bytes = std::uint64_t { capacity } * stride_,
      .stride = stride_,
      .debug_label = name_,
      .domain = domain_,
    });
  if (!created) {
    LOG_F(ERROR, "The GPU has no room for {} rows of '{}': {}", rows, name_,
      created.error().message());
    return false;
  }
  auto larger = Storage {
    .buffer = std::move(created->buffer),
    .srv = created->srv,
    .capacity = capacity,
  };
  const auto uav = internal::CreateBufferUav(
    *gfx_, *larger.buffer, std::uint32_t { sizeof(std::uint32_t) });
  if (!uav) {
    LOG_F(ERROR, "Shaders cannot write '{}': {}", name_, uav.error().message());
    Retire(larger);
    return false;
  }
  larger.uav = *uav;
  Retire(larger_);
  larger_ = std::move(larger);
  return true;
}

auto PersistentBuffer::BeginWrite(graphics::CommandRecorder& recorder) const
  -> void
{
  auto& target = *Target().buffer;
  Track(recorder, target);
  if (larger_.buffer != nullptr && current_.buffer != nullptr) {
    const auto& source = *current_.buffer;
    Track(recorder, source);
    recorder.RequireResourceState(
      source, graphics::ResourceStates::kCopySource);
    recorder.RequireResourceState(target, graphics::ResourceStates::kCopyDest);
    recorder.FlushBarriers();
    recorder.CopyBuffer(target, 0U, source, 0U, source.GetSize());
  }
  recorder.RequireResourceState(
    target, graphics::ResourceStates::kUnorderedAccess);
}

auto PersistentBuffer::EndWrite(graphics::CommandRecorder& recorder) const
  -> void
{
  recorder.RequireResourceStateFinal(
    *Target().buffer, graphics::ResourceStates::kShaderResource);
}

auto PersistentBuffer::Commit() -> void
{
  if (larger_.buffer != nullptr) {
    // Frames on their way still read it.
    Retire(current_);
    current_ = std::exchange(larger_, {});
  }
}

auto PersistentBuffer::Rollback() -> void { Retire(larger_); }

auto PersistentBuffer::Retire(Storage& storage) -> void
{
  if (storage.buffer != nullptr) {
    gfx_->RetireResource(storage.buffer);
    storage = {};
  }
}

} // namespace oxygen::vortex::upload
