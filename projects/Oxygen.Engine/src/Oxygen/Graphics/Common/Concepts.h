//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <concepts>
#include <type_traits>

#include <Oxygen/Composition/Typed.h>

namespace oxygen::graphics {

enum class ResourceViewType : std::uint8_t;
enum class DescriptorVisibility : std::uint8_t;
class Texture;
class Buffer;
class Sampler;

//! For resources that are not textures, buffers or samplers.
struct RegisteredResource { };

//! `T` is in the family of `Base`: it is one, and answers with its type.
/*!
 A class below `Base` that is `OXYGEN_TYPED` too has left the family. Whoever
 looks for a `Base` would not find it.
*/
template <typename T, typename Base>
concept InFamilyOf = std::is_base_of_v<Base, std::remove_cvref_t<T>>
  && std::same_as<typename std::remove_cvref_t<T>::TypedClass, Base>;

template <typename T>
concept TextureResource = InFamilyOf<T, Texture>;

template <typename T>
concept BufferResource = InFamilyOf<T, Buffer>;

template <typename T>
concept SamplerResource = InFamilyOf<T, Sampler>;

template <typename T>
concept AnyResource
  = std::is_base_of_v<RegisteredResource, std::remove_cvref_t<T>>
  && IsTyped<typename std::remove_cvref_t<T>::TypedClass>;

template <typename T>
concept ViewDescription = std::equality_comparable<T> && requires(T vk) {
  { std::hash<T> {}(vk) } -> std::convertible_to<std::size_t>;
  { vk.view_type } -> std::convertible_to<ResourceViewType>;
  { vk.visibility } -> std::convertible_to<DescriptorVisibility>;
};

template <typename T>
concept SupportedResource = TextureResource<T> || BufferResource<T>
  || SamplerResource<T> || AnyResource<T>;

template <typename T>
concept ResourceWithViews = SupportedResource<T> && requires {
  typename T::ViewDescriptionT;
} && ViewDescription<typename T::ViewDescriptionT>;

} // namespace oxygen::graphics
