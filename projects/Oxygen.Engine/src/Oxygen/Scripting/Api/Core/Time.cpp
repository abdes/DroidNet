//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <chrono>
#include <concepts>
#include <type_traits>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Scripting/Api/Core/Time.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>

namespace oxygen::scripting::api {

namespace {

  //! What \p ask finds out about the present frame.
  template <std::invocable<const engine::FrameContext&> Ask>
  auto InFrame(const EngineAccess& now, const Ask& ask)
    -> Result<std::invoke_result_t<Ask, const engine::FrameContext&>, Mistake>
  {
    const auto frame = now.Frame();
    if (frame == nullptr) {
      return Err(Mistake {
        .subject = {},
        .message = "requires active FrameContext, which a script does not have "
                   "while it is loaded",
      });
    }
    return Ok(ask(*frame));
  }

  auto InSeconds(const auto& duration) -> float
  {
    return std::chrono::duration<float>(duration.get()).count();
  }

} // namespace

auto GetDeltaSeconds(const Showing& now, const Time& /*self*/)
  -> Result<float, Mistake>
{
  return InFrame(now, [](const engine::FrameContext& frame) -> float {
    return InSeconds(frame.GetGameDeltaTime());
  });
}

auto GetFixedDeltaSeconds(const Asking& now, const Time& /*self*/)
  -> Result<float, Mistake>
{
  return InFrame(now, [](const engine::FrameContext& frame) -> float {
    return InSeconds(frame.GetFixedDeltaTime());
  });
}

auto GetFrameSequenceNumber(const Showing& now, const Time& /*self*/)
  -> Result<double, Mistake>
{
  return InFrame(now, [](const engine::FrameContext& frame) -> double {
    return static_cast<double>(frame.GetFrameSequenceNumber().get());
  });
}

auto GetTimeScale(const Asking& now, const Time& /*self*/)
  -> Result<float, Mistake>
{
  return InFrame(now, [](const engine::FrameContext& frame) -> float {
    return frame.GetTimeScale();
  });
}

auto GetIsPaused(const Asking& now, const Time& /*self*/)
  -> Result<bool, Mistake>
{
  return InFrame(now, [](const engine::FrameContext& frame) -> bool {
    return frame.IsGamePaused();
  });
}

auto GetInterpolationAlpha(const Showing& now, const Time& /*self*/)
  -> Result<float, Mistake>
{
  return InFrame(now, [](const engine::FrameContext& frame) -> float {
    return frame.GetInterpolationAlpha();
  });
}

auto GetCurrentFps(const Showing& now, const Time& /*self*/)
  -> Result<float, Mistake>
{
  return InFrame(now, [](const engine::FrameContext& frame) -> float {
    return frame.GetCurrentFPS();
  });
}

} // namespace oxygen::scripting::api
