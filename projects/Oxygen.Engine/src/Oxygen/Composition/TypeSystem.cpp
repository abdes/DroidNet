//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <shared_mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/TrulyGlobal.h>
#include <Oxygen/Composition/Detail/TypeSignature.h>
#include <Oxygen/Composition/Internal/FastIntMap.h>
#include <Oxygen/Composition/TypeSystem.h>
#include <Oxygen/Composition/Typed.h>

using oxygen::OtherCopies;
using oxygen::TypeRegistry;
using oxygen::composition::detail::FastIntMap;

namespace {

// The function in Detail/TypeSignature.h, as all compilers write it.
constexpr std::string_view kSignatureFunction = "TypeSignature";

auto StandardHash(const std::string_view name) -> std::size_t
{
  return std::hash<std::string_view> {}(name);
}

auto ReplaceAll(std::string& text, const std::string_view what,
  const std::string_view with) -> void
{
  for (auto at = text.find(what); at != std::string::npos;
    at = text.find(what, at + with.size())) {
    text.replace(at, what.size(), with);
  }
}

//! Removes a word that stands before a name, and not one inside a name.
auto RemoveKeyword(std::string& text, const std::string_view keyword) -> void
{
  constexpr std::string_view kBeforeName = "<, (";
  auto at = text.find(keyword);
  while (at != std::string::npos) {
    if (at == 0 || kBeforeName.contains(text[at - 1])) {
      text.erase(at, keyword.size());
    } else {
      ++at;
    }
    at = text.find(keyword, at);
  }
}

//! The name by which a type is known, from a signature or a plain name.
auto ClassNameFrom(const char* const name) -> std::string
{
  if (name == nullptr || *name == '\0') {
    throw std::invalid_argument("the name of a type cannot be null or empty");
  }
  const std::string_view given { name };
  if (!given.contains(kSignatureFunction)) {
    return std::string { given };
  }
  auto class_name = TypeRegistry::ExtractQualifiedClassName(given);
  if (class_name.empty()) {
    ABORT_F("cannot find the name of a class in `{}`", name);
  }
  return class_name;
}

} // namespace

class TypeRegistry::Impl {
public:
  struct Entry {
    std::string registered_name;
    std::string class_name;
    const void* place; // null for a class that everybody can name
  };

  explicit Impl(const NameHash hash)
    : hash_(hash)
  {
  }

  [[nodiscard]] auto KeyOf(const std::string_view class_name,
    const void* const place) const -> std::uint64_t
  {
    constexpr std::uint64_t kSpread = 31;
    // NOLINTNEXTLINE(*-reinterpret-cast): only its value is needed.
    const auto address = reinterpret_cast<std::uintptr_t>(place);
    return hash_(class_name) ^ (address * kSpread);
  }

  [[nodiscard]] auto EntryOf(const TypeId id) const -> const Entry&
  {
    const auto found = entries_.find(id);
    if (found == entries_.end()) {
      throw std::invalid_argument(
        "no type has the number " + std::to_string(id));
    }
    return found->second;
  }

  NameHash hash_;
  FastIntMap ids_;
  // An entry never moves, so views of its names stay good.
  std::unordered_map<TypeId, Entry> entries_;
  TypeId next_type_id_ = 1;
  std::shared_mutex mutex_;
};

TypeRegistry::TypeRegistry()
  : TypeRegistry(StandardHash)
{
}

TypeRegistry::TypeRegistry(const NameHash hash)
  : impl_(new Impl(hash))
{
}

TypeRegistry::~TypeRegistry() { delete impl_; }

OXYGEN_TRULY_GLOBAL(TypeRegistry, 1)

auto TypeRegistry::Get() -> TypeRegistry&
{
  // With two registries, one number would mean two types. Composition is only
  // there as one DLL, so a second copy of this code is a mistake.
  return GetTrulySingleInstance<TypeRegistry>(
    kTypeRegistryEntry, OtherCopies::kRefuse);
}

auto TypeRegistry::RegisterType(const char* name, const void* place) const
  -> TypeId
{
  auto class_name = ClassNameFrom(name);
  if (!detail::NamesPrivateClass(class_name)) {
    place = nullptr;
  }
  const auto key = impl_->KeyOf(class_name, place);

  const std::unique_lock lock(impl_->mutex_);
  if (TypeId id { 0 }; impl_->ids_.Get(key, id)) {
    const auto& known = impl_->EntryOf(id);
    if (known.class_name != class_name || known.place != place) {
      ABORT_F("the types `{}` and `{}` have the same hash: rename one of them",
        known.class_name, class_name);
    }
    return id;
  }
  const auto id = impl_->next_type_id_++;
  CHECK_F(id != kInvalidTypeId, "TypeId overflow, aborting...");
  impl_->entries_.emplace(id,
    Impl::Entry {
      .registered_name = name,
      .class_name = std::move(class_name),
      .place = place,
    });
  impl_->ids_.Insert(key, id);
  return id;
}

auto TypeRegistry::GetTypeId(const char* name) const -> TypeId
{
  const auto class_name = ClassNameFrom(name);
  const auto key = impl_->KeyOf(class_name, nullptr);

  const std::shared_lock lock(impl_->mutex_);
  if (TypeId id { 0 }; impl_->ids_.Get(key, id)) {
    const auto& known = impl_->EntryOf(id);
    if (known.class_name == class_name && known.place == nullptr) {
      return id;
    }
  }
  throw std::invalid_argument("no type `" + class_name + "` is registered");
}

auto TypeRegistry::GetTypeName(const TypeId id) const -> std::string_view
{
  const std::shared_lock lock(impl_->mutex_);
  return impl_->EntryOf(id).registered_name;
}

auto TypeRegistry::GetTypeNamePretty(const TypeId id) const -> std::string_view
{
  const std::shared_lock lock(impl_->mutex_);
  return impl_->EntryOf(id).class_name;
}

auto TypeRegistry::ExtractQualifiedClassName(std::string_view signature)
  -> std::string
{
  constexpr std::string_view kMsvcAfter = ">(void)";
  constexpr std::string_view kOthersBefore = "T = ";

  const auto function = signature.find(kSignatureFunction);
  if (function == std::string_view::npos) {
    return {};
  }
  signature.remove_prefix(function + kSignatureFunction.size());

  auto end = std::string_view::npos;
  if (signature.starts_with('<')) {
    // MSVC: TypeSignature<class a::Winch>(void) noexcept
    signature.remove_prefix(1);
    end = signature.rfind(kMsvcAfter);
  } else if (const auto begin = signature.find(kOthersBefore);
    begin != std::string_view::npos) {
    // Clang: TypeSignature() [T = a::Winch]
    // GCC:   TypeSignature() [with T = a::Winch]
    signature.remove_prefix(begin + kOthersBefore.size());
    end = signature.rfind(']');
  }
  if (end == std::string_view::npos) {
    return {};
  }

  std::string name { signature.substr(0, end) };
  for (const std::string_view unnamed : std::to_array<std::string_view>({
         "`anonymous-namespace'",
         "`anonymous namespace'",
         "{anonymous}",
       })) {
    ReplaceAll(name, unnamed, "(anonymous namespace)");
  }
  for (const std::string_view keyword : std::to_array<std::string_view>({
         "class ",
         "struct ",
         "enum ",
         "union ",
       })) {
    RemoveKeyword(name, keyword);
  }
  ReplaceAll(name, ", ", ",");
  while (name.contains(" >")) {
    ReplaceAll(name, " >", ">");
  }
  return name;
}
