//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include <vector>

#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Vortex/Passes/Generated.RowWriteContracts.h>
#include <Oxygen/Vortex/Types/Generated.DrawContracts.h>

namespace oxygen::vortex::testing {

//! The buffers of rows as the GPU has them, at their UAVs.
class GpuRows {
public:
  //! Does with the uploads of one `RowWritePass::Write` what the shader does.
  /*!
   Places are left out, since another shader writes them.

   \return What was written.
  */
  auto Write(const std::span<const std::span<const std::byte>> uploads)
    -> std::vector<RowWriteBatch>
  {
    if (uploads.empty()) {
      return {};
    }
    // One upload for each batch, and at last one that describes them.
    auto batches = std::vector<RowWriteBatch>(uploads.size() - 1U);
    std::memcpy(batches.data(), uploads.back().data(),
      batches.size() * sizeof(RowWriteBatch));
    constexpr auto kPlaceWords = sizeof(ShapeRow) / sizeof(std::uint32_t);
    for (auto i = std::size_t { 0U }; i < batches.size(); ++i) {
      if (batches.at(i).row_words != kPlaceWords) {
        Write(batches.at(i), uploads[i]);
      }
    }
    return batches;
  }

  //! A buffer that grew has a copy of what the old one had.
  auto Move(const ShaderVisibleIndex before, const ShaderVisibleIndex after)
    -> void
  {
    if (after != before && words_.contains(before)) {
      words_[after] = words_.at(before);
    }
  }

  [[nodiscard]] auto WordsOf(const ShaderVisibleIndex uav) const
    -> std::span<const std::uint32_t>
  {
    return words_.at(uav);
  }

  template <typename Row>
  [[nodiscard]] auto Read(
    const ShaderVisibleIndex uav, const std::size_t index) const -> Row
  {
    constexpr auto kWords = sizeof(Row) / sizeof(std::uint32_t);
    const auto words = WordsOf(uav);
    if ((index + 1U) * kWords > words.size()) {
      throw std::out_of_range("the GPU has no such row");
    }
    auto row = Row {};
    std::memcpy(
      &row, words.subspan(index * kWords, kWords).data(), sizeof(row));
    return row;
  }
  template <typename Row>
  [[nodiscard]] auto ReadFirst(const ShaderVisibleIndex uav,
    const std::size_t count) const -> std::vector<Row>
  {
    auto rows = std::vector<Row> {};
    for (auto i = std::size_t { 0U }; i < count; ++i) {
      rows.push_back(Read<Row>(uav, i));
    }
    return rows;
  }

private:
  auto Write(const RowWriteBatch& batch, const std::span<const std::byte> bytes)
    -> void
  {
    const auto entry_words = std::size_t { batch.row_words } + 1U;
    auto entries = std::vector<std::uint32_t>(batch.row_count * entry_words);
    std::memcpy(
      entries.data(), bytes.data(), entries.size() * sizeof(std::uint32_t));
    auto& rows = words_[batch.rows_uav];
    for (auto entry = std::span { std::as_const(entries) }; !entry.empty();
      entry = entry.subspan(entry_words)) {
      const auto first = std::size_t { entry.front() } * batch.row_words;
      rows.resize((std::max)(rows.size(), first + batch.row_words));
      std::ranges::copy(entry.subspan(1U, batch.row_words),
        std::span { rows }.subspan(first).begin());
    }
  }

  std::unordered_map<ShaderVisibleIndex, std::vector<std::uint32_t>> words_;
};

} // namespace oxygen::vortex::testing
