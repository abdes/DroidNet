//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <concepts>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>

#include <glm/mat4x4.hpp>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Vortex/Passes/Generated.RowWriteContracts.h>
#include <Oxygen/Vortex/Types/Generated.DrawContracts.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>
#include <Oxygen/Vortex/Upload/PersistentStructuredBuffer.h>
#include <Oxygen/Vortex/Upload/TransientStructuredBuffer.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen {
class Graphics;
} // namespace oxygen

namespace oxygen::vortex::upload {
class InlineTransfersCoordinator;
class StagingProvider;
} // namespace oxygen::vortex::upload

namespace oxygen::vortex {

//! What becomes of the last place of a shape when its row is written.
enum class PlaceChange : std::uint32_t {
  kReset = kPlaceReset, //!< It becomes the new one, so there is no motion.
  kMove = kPlaceMove, //!< It becomes the one that the shape had.
  kCorrect = kPlaceCorrect, //!< It stays: the shape has moved already.
  //! It becomes the one that the shape has, and this one stays.
  kRest = kPlaceRest,
  kKeep = kPlaceKeep, //!< Both stay. Only something else of the row changed.
};

//! Has the GPU write the `ShapeRow` of a shape.
struct PlaceWrite {
  ShapeIndex shape {};
  PlaceChange change { PlaceChange::kReset };
  std::uint32_t has_moved { 0U }; //!< As in the row, whatever the change is.
  glm::mat4 world { 1.0F };
};
static_assert(sizeof(PlaceWrite) == kPlaceWriteWords * sizeof(std::uint32_t));

//! Rows of one buffer that wait in upload memory, each with its index.
/*!
 `RowWritePass` makes it, and writes it in the same frame.
*/
class RowBatch {
private:
  friend class RowWritePass;

  enum class Kernel : std::uint8_t { kRows, kPlaces };

  Kernel kernel_ { Kernel::kRows };
  observer_ptr<upload::PersistentBuffer> target_;
  ShaderVisibleIndex entries_ { kInvalidShaderVisibleIndex };
  std::uint32_t row_words_ { 0U };
  std::uint32_t row_count_ { 0U };
  //! The number of rows that the buffer has to have room for.
  std::uint32_t room_ { 0U };
};

//! Writes the rows that changed to their places on the GPU.
/*!
 A shader does it, with one dispatch for each batch, however many rows are in
 it. All batches are in one command list on the graphics queue. When there is
 none, there is no command list.
*/
class RowWritePass {
public:
  //! Also the name of its command list.
  static constexpr std::string_view kName = "Vortex.RowWrite";
  //! Rows that a batch can have: what one dispatch can write.
  static constexpr std::uint32_t kMaxBatchRows = 65'535U * 64U;

  OXGN_VRTX_API RowWritePass(observer_ptr<Graphics> gfx,
    upload::StagingProvider& staging,
    observer_ptr<upload::InlineTransfersCoordinator> inline_transfers);
  OXGN_VRTX_API ~RowWritePass();

  OXYGEN_MAKE_NON_COPYABLE(RowWritePass)
  OXYGEN_MAKE_NON_MOVABLE(RowWritePass)

  //! Puts the rows at `indices` into upload memory.
  /*!
   \param indices Each once, and at least one.
   \param row_of Gives the row at an index.
   \return None when there is no memory, or when there are too many rows.
  */
  template <typename Row, typename Index, typename RowOf>
    requires std::same_as<
      std::remove_cvref_t<std::invoke_result_t<RowOf&, Index>>, Row>
  [[nodiscard]] auto MakeBatch(
    upload::PersistentStructuredBuffer<Row, Index>& target,
    const std::type_identity_t<std::span<const Index>> indices, RowOf row_of)
    -> std::optional<RowBatch>
  {
    constexpr auto kRowWords = sizeof(Row) / sizeof(std::uint32_t);
    using Words = std::array<std::uint32_t, kRowWords>;

    auto batch = RowBatch {};
    batch.target_ = observer_ptr<upload::PersistentBuffer> { &target };
    batch.row_words_ = std::uint32_t { kRowWords };
    batch.row_count_ = static_cast<std::uint32_t>(indices.size());
    auto entries = AllocateEntries(batch, 1U + kRowWords);
    if (entries.empty()) {
      return std::nullopt;
    }
    for (const auto index : indices) {
      const std::uint32_t u_index = index.get();
      batch.room_ = (std::max)(batch.room_, u_index + 1U);
      entries.front() = u_index;
      std::ranges::copy(
        std::bit_cast<Words>(row_of(index)), entries.subspan(1U).begin());
      entries = entries.subspan(1U + kRowWords);
    }
    return batch;
  }

  //! Puts where shapes are now into upload memory.
  /*!
   The GPU has the last places already, and makes the normals itself.

   \param places Each shape once, and at least one.
   \return None when there is no memory, or when there are too many.
  */
  OXGN_VRTX_NDAPI auto MakeBatch(
    upload::PersistentStructuredBuffer<ShapeRow, ShapeIndex>& target,
    std::span<const PlaceWrite> places) -> std::optional<RowBatch>;

  //! Writes all `batches`, and lets their buffers grow where they have to.
  /*!
   \param batches Those of this frame. No row is in two of them.
   \return Whether it was submitted. When it was not, no row was written, and
   the buffers are as before.
  */
  OXGN_VRTX_NDAPI auto Write(std::span<const RowBatch> batches) -> bool;

private:
  //! Memory for the entries of `batch`, one for each row. Empty when there is
  //! none.
  OXGN_VRTX_NDAPI auto AllocateEntries(
    RowBatch& batch, std::uint32_t entry_words) -> std::span<std::uint32_t>;
  [[nodiscard]] auto PublishConstants(std::span<const RowBatch> batches)
    -> ShaderVisibleIndex;
  [[nodiscard]] auto Submit(std::span<const RowBatch> batches) -> bool;

  observer_ptr<Graphics> gfx_;
  upload::TransientStructuredBuffer entries_;
  upload::TransientStructuredBuffer constants_;
};

} // namespace oxygen::vortex
