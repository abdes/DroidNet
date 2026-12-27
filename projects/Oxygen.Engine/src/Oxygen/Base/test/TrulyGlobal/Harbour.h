//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <mutex>
#include <string>

#if defined(_WIN32)
#  define TEST_MODULE_EXPORT extern "C" __declspec(dllexport)
#else
#  define TEST_MODULE_EXPORT extern "C" __attribute__((visibility("default")))
#endif

namespace harbour {

//! The plugins have copies of its code, and the program has none.
class Clock {
public:
  static auto Get() -> Clock&;

  auto Tick() -> int
  {
    const std::scoped_lock lock(mutex_);
    return ++ticks_;
  }

private:
  std::mutex mutex_;
  int ticks_ { 0 };
#ifdef TEST_CLOCK_WITH_ZONE // from another version of the header
  std::string zone_;
#endif
};

//! The program and the plugins have copies of its code.
class Bell {
public:
  static auto Get() -> Bell&;
};

} // namespace harbour
