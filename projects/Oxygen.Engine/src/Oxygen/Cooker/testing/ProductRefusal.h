//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Content/ContentLoadError.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/CookedFormatError.h>
#include <Oxygen/Data/PakFormat_core.h>
#include <Oxygen/Data/SceneAsset.h>

namespace oxygen::cooker::testing {

//! An artifact a builder of the kit does not return: the product loader
//! refuses it, with the code it refuses with.
class DescriptorRefused final : public std::logic_error {
public:
  //! The defect of the format, or the rule of the engine, it breaks.
  using Code = std::variant<data::CookedDefect, content::ContentLoadFailure>;

  DescriptorRefused(const std::string& message, Code code)
    : std::logic_error(message)
    , code_(code)
  {
  }

  [[nodiscard]] auto Reason() const noexcept -> const Code& { return code_; }

private:
  Code code_;
};

//! The code the product refuses with what `build` builds; none when it
//! builds. An exception without a code leaves this function.
/*!
 ```cpp
 EXPECT_EQ(BuildRefusal([&wood] -> auto { return wood.Bytes(); }),
   DescriptorRefused::Code(CookedDefect::kInvalidValue));
 ```
*/
template <typename Build>
[[nodiscard]] auto BuildRefusal(const Build& build)
  -> std::optional<DescriptorRefused::Code>
{
  try {
    static_cast<void>(build());
  } catch (const DescriptorRefused& refused) {
    return refused.Reason();
  }
  return std::nullopt;
}

//! The defect the content hash check refuses the descriptor `bytes` with,
//! whatever asset they describe.
/*!
 @return No defect when the descriptor records the hash of its bytes.
*/
[[nodiscard]] auto ContentHashRefusal(std::span<const std::byte> bytes)
  -> std::optional<data::CookedDefect>;

//! The defect the product refuses the scene descriptor `bytes` with.
/*!
 Reads `bytes` with the scene reader (`data::SceneAsset`) and with the
 scene loader, which a mount uses, so a test of a rule covers both.

 ```cpp
 auto bytes = scene.Bytes();
 DescriptorDefects::DropEnvironmentBlock(bytes);
 EXPECT_EQ(SceneRefusal(bytes), CookedDefect::kMissingPart);
 ```

 @return No defect when both accept the scene.
 @throw std::logic_error When one refuses without a defect, or the two
   disagree.
*/
[[nodiscard]] auto SceneRefusal(std::span<const std::byte> bytes)
  -> std::optional<data::CookedDefect>;

//! The defect the product refuses the physics sidecar descriptor `bytes`
//! with.
/*!
 Reads `bytes` with the sidecar reader (`data::PhysicsSceneAsset`) and with
 the sidecar loader, which a mount uses, so a test of a rule covers both.

 @return No defect when both accept the sidecar.
 @throw std::logic_error When one refuses without a defect, or the two
   disagree.
*/
[[nodiscard]] auto SidecarRefusal(std::span<const std::byte> bytes)
  -> std::optional<data::CookedDefect>;

//! The defect that keeps the physics sidecar descriptor `sidecar` from
//! pairing with `scene`.
/*!
 @return No defect when the sidecar was cooked for the nodes of `scene`.
 @throw std::logic_error When the sidecar reader refuses the sidecar itself.
*/
[[nodiscard]] auto SidecarTargetRefusal(const data::SceneAsset& scene,
  std::span<const std::byte> sidecar) -> std::optional<data::CookedDefect>;

//! The defect the product refuses the geometry descriptor `bytes` with.
/*!
 Reads `bytes` with the geometry loader, which a mount uses; the meshes'
 buffers are bound after it, and checked then. Given the `references` a cook
 recorded, the loader also checks those the geometry uses, as a mount does.

 @return No defect when the loader accepts the geometry.
 @throw std::logic_error When the loader refuses without a defect.
*/
[[nodiscard]] auto GeometryRefusal(std::span<const std::byte> bytes,
  observer_ptr<const data::AssetReferences> references = {})
  -> std::optional<data::CookedDefect>;

//! The rule of the engine the geometry loader refuses the geometry
//! descriptor `bytes` for, when they follow their format.
/*!
 @return No failure when the loader accepts the geometry.
 @throw std::logic_error When the loader refuses for another reason, such as
   a defect of the format.
*/
[[nodiscard]] auto GeometryRuleRefusal(std::span<const std::byte> bytes)
  -> std::optional<content::ContentLoadFailure>;

//! The defect the product refuses the material descriptor `bytes` with.
/*!
 Reads `bytes` with the material loader, which a mount uses.

 @return No defect when the loader accepts the material.
 @throw std::logic_error When the loader refuses without a defect.
*/
[[nodiscard]] auto MaterialRefusal(std::span<const std::byte> bytes)
  -> std::optional<data::CookedDefect>;

//! The defect the product refuses the script descriptor `bytes` with, read
//! with the script loader, which a mount uses.
/*!
 @return No defect when the loader accepts the script.
 @throw std::logic_error When the loader refuses without a defect.
*/
[[nodiscard]] auto ScriptRefusal(std::span<const std::byte> bytes)
  -> std::optional<data::CookedDefect>;

//! The defect the product refuses the physics material descriptor `bytes`
//! with, read with the physics material loader, which a mount uses.
/*!
 @return No defect when the loader accepts the material.
 @throw std::logic_error When the loader refuses without a defect.
*/
[[nodiscard]] auto PhysicsMaterialRefusal(std::span<const std::byte> bytes)
  -> std::optional<data::CookedDefect>;

//! The defect the product refuses the collision shape descriptor `bytes`
//! with, read with the collision shape loader, which a mount uses.
/*!
 @return No defect when the loader accepts the shape.
 @throw std::logic_error When the loader refuses without a defect.
*/
[[nodiscard]] auto CollisionShapeRefusal(std::span<const std::byte> bytes)
  -> std::optional<data::CookedDefect>;

//! The rule of the engine the collision shape loader refuses `bytes` for,
//! when they follow their format.
/*!
 @return No failure when the loader accepts the shape.
 @throw std::logic_error When the loader refuses for another reason, such as
   a defect of the format.
*/
[[nodiscard]] auto CollisionShapeRuleRefusal(std::span<const std::byte> bytes)
  -> std::optional<content::ContentLoadFailure>;

//! The defect the product refuses the input action descriptor `bytes` with,
//! read with the input action loader, which a mount uses.
/*!
 @return No defect when the loader accepts the action.
 @throw std::logic_error When the loader refuses without a defect.
*/
[[nodiscard]] auto InputActionRefusal(std::span<const std::byte> bytes)
  -> std::optional<data::CookedDefect>;

//! The rule of the engine the input action loader refuses `bytes` for, when
//! they follow their format.
/*!
 @return No failure when the loader accepts the action.
 @throw std::logic_error When the loader refuses for another reason, such as
   a defect of the format.
*/
[[nodiscard]] auto InputActionRuleRefusal(std::span<const std::byte> bytes)
  -> std::optional<content::ContentLoadFailure>;

//! The defect the product refuses the input mapping context descriptor
//! `bytes` with, read with the context loader, which a mount uses.
/*!
 @return No defect when the loader accepts the context.
 @throw std::logic_error When the loader refuses without a defect.
*/
[[nodiscard]] auto InputContextRefusal(std::span<const std::byte> bytes)
  -> std::optional<data::CookedDefect>;

//! The rule of the engine the input mapping context loader refuses `bytes`
//! for, when they follow their format.
/*!
 @return No failure when the loader accepts the context.
 @throw std::logic_error When the loader refuses for another reason, such as
   a defect of the format.
*/
[[nodiscard]] auto InputContextRuleRefusal(std::span<const std::byte> bytes)
  -> std::optional<content::ContentLoadFailure>;

//! The defect the product refuses the texture row `desc` and its `payload`
//! with.
/*!
 Reads them with the texture loader, which a mount uses, as it reads them:
 the row from the descriptor stream, the payload already read in full.

 @return No defect when the loader accepts the texture.
 @throw std::logic_error When the loader refuses without a defect.
*/
[[nodiscard]] auto TextureRefusal(
  const data::pak::core::TextureResourceDesc& desc,
  std::span<const std::byte> payload) -> std::optional<data::CookedDefect>;

//! The defect the product refuses the buffer row `desc` and its `payload`
//! with, read as `TextureRefusal` reads a texture.
/*!
 @return No defect when the loader accepts the buffer.
 @throw std::logic_error When the loader refuses without a defect.
*/
[[nodiscard]] auto BufferRefusal(
  const data::pak::core::BufferResourceDesc& desc,
  std::span<const std::byte> payload) -> std::optional<data::CookedDefect>;

//! The defect the product refuses the buffer row bytes `row` with, which
//! may end before a whole row; the row's payload is empty.
/*!
 @return No defect when the loader accepts the buffer.
 @throw std::logic_error When the loader refuses without a defect.
*/
[[nodiscard]] auto BufferRowRefusal(std::span<const std::byte> row)
  -> std::optional<data::CookedDefect>;

//! The defect the pak `bytes` hold is refused with when `content::PakFile`
//! opens it, without checking its CRC, so a test of a rule needs no new CRC.
/*!
 @return No defect when the pak opens.
 @throw std::logic_error When it is refused without a defect.
*/
[[nodiscard]] auto PakRefusal(std::span<const std::byte> bytes)
  -> std::optional<data::CookedDefect>;

//! The defect the CRC check refuses the pak `bytes` hold with, once open.
/*!
 @return No defect when the CRC matches, or the pak records none.
 @throw data::CookedFormatError When the pak does not open.
 @throw std::logic_error When the check fails without a defect.
*/
[[nodiscard]] auto PakCrcRefusal(std::span<const std::byte> bytes)
  -> std::optional<data::CookedDefect>;

//! The defect decoding the browse index `bytes`, of a pak of `texture_count`
//! texture rows, is refused with.
/*!
 @return No defect when it decodes.
 @throw std::logic_error When it is refused without a defect.
*/
[[nodiscard]] auto BrowseIndexRefusal(std::span<const std::byte> bytes,
  uint32_t texture_count) -> std::optional<data::CookedDefect>;

//! The defect the loose cooked index `bytes` is refused with when
//! `content::lc::LooseCookedIndex` loads it.
/*!
 @return No defect when the index loads.
 @throw std::logic_error When it is refused without a defect.
*/
[[nodiscard]] auto LooseIndexRefusal(std::span<const std::byte> bytes)
  -> std::optional<data::CookedDefect>;

} // namespace oxygen::cooker::testing
