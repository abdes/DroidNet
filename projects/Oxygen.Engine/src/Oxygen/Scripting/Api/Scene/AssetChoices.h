//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <memory>
#include <string>
#include <variant>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>

//! \file
//! How a script says which geometry or material it means.

namespace oxygen::scripting::api::scene {

using GeometryPtr = std::shared_ptr<const data::GeometryAsset>;
using MaterialPtr = std::shared_ptr<const data::MaterialAsset>;
using ScriptPtr = std::shared_ptr<const data::ScriptAsset>;

//! A geometry that a script has, or a text: the word for a simple form, such as
//! `sphere`, or the reference of a geometry that is loaded.
using GeometryChoice = std::variant<std::string, GeometryPtr>;

//! A material that a script has, or the reference of one that is loaded.
using MaterialChoice = std::variant<std::string, MaterialPtr>;

//! A script asset that a script has, or the reference of one that is loaded.
using ScriptChoice = std::variant<std::string, ScriptPtr>;

//! What a script means. A text that means nothing is a mistake. There is one
//! geometry for each form, however many nodes show it.
auto FindGeometry(const EngineAccess& engine, const GeometryChoice& choice)
  -> Result<GeometryPtr, Mistake>;
auto FindMaterial(const EngineAccess& engine, const MaterialChoice& choice)
  -> Result<MaterialPtr, Mistake>;

//! The script, or null when it is not loaded.
auto FindScript(const EngineAccess& engine, const ScriptChoice& choice)
  -> ScriptPtr;

//! Which material or script it is. It need not be loaded.
auto KeyOf(const MaterialChoice& choice) -> Result<data::AssetKey, Mistake>;
auto KeyOf(const ScriptChoice& choice) -> Result<data::AssetKey, Mistake>;

} // namespace oxygen::scripting::api::scene
