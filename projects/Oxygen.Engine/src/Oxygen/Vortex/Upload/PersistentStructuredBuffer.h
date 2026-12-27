//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Bindless/Generated.BindlessAbi.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen {
class Graphics;
} // namespace oxygen

namespace oxygen::graphics {
class Buffer;
class CommandRecorder;
} // namespace oxygen::graphics

namespace oxygen::vortex::upload {

//! What `PersistentStructuredBuffer` does whatever the type of its rows.
/*!
 ### How it is written

 1. `Reserve` makes room for the rows, in a larger buffer when they do not fit.
 2. `BeginWrite` has the larger buffer get a copy of all rows, and lets shaders
    write. `EndWrite` lets them read again.
 3. `Commit` when this was submitted, or `Rollback` when it was not.

 Until `Commit`, everybody reads the buffer as it was.
*/
class PersistentBuffer {
public:
  OXYGEN_MAKE_NON_COPYABLE(PersistentBuffer)
  OXYGEN_MAKE_NON_MOVABLE(PersistentBuffer)

  //! Where shaders read the rows. It becomes another one when the buffer grows,
  //! and is invalid until something was written.
  [[nodiscard]] auto GetSrv() const noexcept -> ShaderVisibleIndex
  {
    return current_.srv;
  }

  //! The buffer that `GetSrv` shows. None until something was written.
  [[nodiscard]] auto GetBuffer() const noexcept
    -> observer_ptr<const graphics::Buffer>
  {
    return observer_ptr<const graphics::Buffer> { current_.buffer.get() };
  }

  //! Its video memory in bytes, with the room for more rows.
  [[nodiscard]] auto GetSize() const noexcept -> std::uint64_t
  {
    return std::uint64_t { current_.capacity } * stride_;
  }

  //! Where a shader writes the rows, as single words of 32 bits.
  [[nodiscard]] auto GetUav() const noexcept -> ShaderVisibleIndex
  {
    return Target().uav;
  }

  //! Makes room for this number of rows. False when the GPU has none.
  OXGN_VRTX_NDAPI auto Reserve(std::uint32_t rows) -> bool;

  //! \pre `Reserve` has made room.
  OXGN_VRTX_API auto BeginWrite(graphics::CommandRecorder& recorder) const
    -> void;
  OXGN_VRTX_API auto EndWrite(graphics::CommandRecorder& recorder) const
    -> void;

  OXGN_VRTX_API auto Commit() -> void;
  OXGN_VRTX_API auto Rollback() -> void;

protected:
  OXGN_VRTX_API PersistentBuffer(observer_ptr<Graphics> gfx, std::string name,
    std::uint32_t stride, bindless::DomainToken domain);
  OXGN_VRTX_API ~PersistentBuffer();

private:
  struct Storage {
    std::shared_ptr<graphics::Buffer> buffer;
    ShaderVisibleIndex srv { kInvalidShaderVisibleIndex };
    ShaderVisibleIndex uav { kInvalidShaderVisibleIndex };
    std::uint32_t capacity { 0U }; //!< In rows.
  };

  //! The one that is written now.
  [[nodiscard]] auto Target() const noexcept -> const Storage&
  {
    return larger_.buffer != nullptr ? larger_ : current_;
  }
  auto Retire(Storage& storage) -> void;

  observer_ptr<Graphics> gfx_;
  std::string name_;
  std::uint32_t stride_;
  bindless::DomainToken domain_;
  Storage current_;
  //! Takes the place of `current_` with `Commit`. None when all rows fit.
  Storage larger_;
};

//! Rows that stay in video memory, each at its index, as many as there are.
/*!
 It is the sibling of `TransientStructuredBuffer`, which is for data that is new
 in each frame. There is no copy of the rows on the CPU. `RowWritePass` writes
 those that changed, on the graphics queue: what was recorded before reads the
 rows as they were, and what is recorded later reads the new ones.

 Rows keep their index when the buffer grows.
*/
template <typename Row, typename Index>
class PersistentStructuredBuffer final : public PersistentBuffer {
public:
  static_assert(std::is_trivially_copyable_v<Row>);
  static_assert(sizeof(Row) % sizeof(std::uint32_t) == 0U,
    "a shader writes rows as words of 32 bits");

  PersistentStructuredBuffer(const observer_ptr<Graphics> gfx, std::string name,
    const bindless::DomainToken domain = bindless::generated::kGlobalSrvDomain)
    : PersistentBuffer(
        gfx, std::move(name), std::uint32_t { sizeof(Row) }, domain)
  {
  }

  ~PersistentStructuredBuffer() = default;

  OXYGEN_MAKE_NON_COPYABLE(PersistentStructuredBuffer)
  OXYGEN_MAKE_NON_MOVABLE(PersistentStructuredBuffer)
};

} // namespace oxygen::vortex::upload
