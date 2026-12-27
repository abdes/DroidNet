//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowMaps.h>
#include <Oxygen/Vortex/Shadows/Types/Generated.ShadowContracts.h>
#include <Oxygen/Vortex/Shadows/Types/LocalShadows.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>
#include <Oxygen/Vortex/Upload/PersistentStructuredBuffer.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen {
class Graphics;
} // namespace oxygen

namespace oxygen::vortex {
class RowWritePass;
} // namespace oxygen::vortex

namespace oxygen::vortex::shadows::internal {

//! How a view reads the shadow of one local light, and from what its record is
//! made.
/*!
 Two equal ones have the same reference and the same record.
*/
struct LocalShadowEntry {
  std::uint32_t coverage { kShadowCoverageNoRequest };
  std::uint32_t projection { kShadowProjectionNone };
  //! From `ShadowedLocalLights::changes`.
  std::uint32_t light_change { 0U };
  std::uint32_t resolution { 0U };
  ShaderVisibleIndex surface { kInvalidShaderVisibleIndex };
  ShadowArrayLayer first_layer { kInvalidShadowArrayLayer };
  float strength { 0.0F };
  std::uint32_t pcf_samples { 0U };

  auto operator==(const LocalShadowEntry&) const -> bool = default;
};

//! How a view reads the shadows of its local lights, at the `LocalLightIndex`.
/*!
 \pre All of its maps are drawn.
*/
OXGN_VRTX_NDAPI auto DescribeLocalShadows(const ShadowedLocalLights& shadowed,
  const ViewLocalShadows& view, std::uint32_t point_pcf_samples)
  -> std::vector<LocalShadowEntry>;

//! The same as records, for tools and tests.
OXGN_VRTX_NDAPI auto DescribeRecords(std::span<const LocalShadowEntry> entries,
  const ShadowedLocalLights& shadowed) -> LocalShadows;

//! Which shadow map each local light has in one view, as shaders read it.
/*!
 A reference and a record are at the `LocalLightIndex` of the light. So nothing
 of another light changes when one comes into the picture. Only what is
 different is sent.
*/
class LocalShadowTables {
public:
  OXGN_VRTX_API explicit LocalShadowTables(observer_ptr<Graphics> gfx);
  OXGN_VRTX_API ~LocalShadowTables();

  OXYGEN_MAKE_NON_COPYABLE(LocalShadowTables)
  OXYGEN_MAKE_NON_MOVABLE(LocalShadowTables)

  //! Has the GPU read these entries from now on.
  /*!
   \return False when they could not be sent. The view must not be drawn then,
   and the next call sends the same ones again.
  */
  OXGN_VRTX_NDAPI auto Send(std::vector<LocalShadowEntry> entries,
    const ShadowedLocalLights& shadowed, RowWritePass& row_write_pass) -> bool;

  //! Those that the GPU has.
  [[nodiscard]] auto Entries() const noexcept
    -> std::span<const LocalShadowEntry>
  {
    return sent_;
  }
  [[nodiscard]] auto References() const noexcept -> ShaderVisibleIndex
  {
    return references_.GetSrv();
  }
  //! Invalid as long as no light had such a map.
  [[nodiscard]] auto SpotRecords() const noexcept -> ShaderVisibleIndex
  {
    return spots_.GetSrv();
  }
  [[nodiscard]] auto PointRecords() const noexcept -> ShaderVisibleIndex
  {
    return points_.GetSrv();
  }

private:
  template <typename Row>
  using Buffer = upload::PersistentStructuredBuffer<Row, LocalLightIndex>;

  std::vector<LocalShadowEntry> sent_;
  Buffer<LightShadowReference> references_;
  Buffer<ProjectedLocalShadowRecord> spots_;
  Buffer<CubeLocalShadowRecord> points_;
};

} // namespace oxygen::vortex::shadows::internal
