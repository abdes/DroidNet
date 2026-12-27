//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <memory>
#include <utility>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Vortex/Resources/ResidentTextures.h>
#include <Oxygen/Vortex/Types/TextureRevision.h>

namespace oxygen::vortex::resources {

auto ResidentTextures::Find(const content::ResourceKey& key) const noexcept
  -> observer_ptr<const ResidentTexture>
{
  const auto found = textures_.find(key);
  return observer_ptr<const ResidentTexture> {
    found != textures_.end() ? found->second.get() : nullptr,
  };
}

auto ResidentTextures::Hold(const content::ResourceKey& key) const noexcept
  -> TextureHold
{
  const auto found = textures_.find(key);
  return found != textures_.end() ? found->second : nullptr;
}

auto ResidentTextures::IsHeld(const content::ResourceKey& key) const noexcept
  -> bool
{
  const auto found = textures_.find(key);
  return found != textures_.end() && found->second.use_count() > 1;
}

auto ResidentTextures::RevisionOf(const ShaderVisibleIndex index) const noexcept
  -> TextureRevision
{
  const auto found = index_revisions_.find(index);
  return found != index_revisions_.end() ? found->second : TextureRevision {};
}

auto ResidentTextures::Add(
  const content::ResourceKey& key, ResidentTexture texture) -> ResidentTexture&
{
  const auto [place, added] = textures_.try_emplace(
    key, std::make_shared<ResidentTexture>(std::move(texture)));
  DCHECK_F(added, "texture {} has a place already", key);
  return *place->second;
}

auto ResidentTextures::RenewIndex(const ShaderVisibleIndex index) -> void
{
  auto& revision = index_revisions_[index];
  revision = NextRevision();
}

auto ResidentTextures::SetIndex(
  ResidentTexture& texture, const ShaderVisibleIndex index) noexcept -> void
{
  if (texture.index == index) {
    return;
  }
  texture.index = index;
  texture.revision = NextRevision();
}

auto ResidentTextures::NextRevision() noexcept -> TextureRevision
{
  latest_revision_ = TextureRevision { latest_revision_.get() + 1U };
  return latest_revision_;
}

} // namespace oxygen::vortex::resources
