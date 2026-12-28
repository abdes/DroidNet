//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdio>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/Macros.h>

namespace oxygen::testing {

//! Takes the log messages of a scope, for a test that expects them.
/*!
 A captured message is not printed; all others are, as usual. A fatal message is
 always printed, after all that was captured until then, because the program
 ends there.

 It keeps the prefix (scope markers, check failures) and the text of each
 message, without the preamble.

 ```cpp
 const ScopedLogCapture warnings { "Refused", loguru::Verbosity_WARNING };
 DoWhatIsRefused();
 EXPECT_FALSE(warnings.Messages().empty());
 ```
*/
class ScopedLogCapture {
public:
  using Predicate = std::function<bool(const loguru::Message&)>;

  //! Captures until it is destroyed.
  /*!
   \param id             A name that no other capture has at the same time.
   \param max_verbosity  Captures messages up to this verbosity:
     `Verbosity_ERROR` takes errors, `Verbosity_WARNING` also warnings.
   \param filter         Captures only messages it returns true for; optional.
  */
  explicit ScopedLogCapture(std::string id = "ScopedLogCapture",
    const loguru::Verbosity max_verbosity = loguru::Verbosity_9,
    Predicate filter = {})
    : id_(std::move(id))
    , max_verbosity_(max_verbosity)
    , filter_(std::move(filter))
    , was_printing_(std::exchange(loguru::g_log_to_stderr, false))
  {
    // It sees every message, to print those it does not capture.
    loguru::add_callback(
      id_.c_str(), &ScopedLogCapture::OnLog, this, loguru::Verbosity_MAX);
  }

  OXYGEN_MAKE_NON_COPYABLE(ScopedLogCapture)
  OXYGEN_MAKE_NON_MOVABLE(ScopedLogCapture)

  ~ScopedLogCapture()
  {
    static_cast<void>(loguru::remove_callback(id_.c_str()));
    loguru::g_log_to_stderr = was_printing_;
  }

  //! Whether a captured message contains `needle`.
  [[nodiscard]] auto Contains(const std::string_view needle) const -> bool
  {
    return Count(needle) > 0;
  }

  //! How many captured messages contain `needle`.
  [[nodiscard]] auto Count(const std::string_view needle) const -> int
  {
    auto count = 0;
    for (const auto& message : messages_) {
      if (message.contains(needle)) {
        ++count;
      }
    }
    return count;
  }

  //! The captured messages, one per line.
  [[nodiscard]] auto Text() const -> std::string
  {
    std::string text;
    for (const auto& message : messages_) {
      text += message;
      text += '\n';
    }
    return text;
  }

  //! The captured messages, oldest first.
  [[nodiscard]] auto Messages() const -> const std::vector<std::string>&
  {
    return messages_;
  }

  //! Forgets the captured messages, and goes on capturing.
  auto Clear() -> void { messages_.clear(); }

private:
  static auto OnLog(void* const user_data, const loguru::Message& message)
    -> void
  {
    static_cast<ScopedLogCapture*>(user_data)->Take(message);
  }

  auto Take(const loguru::Message& message) -> void
  {
    const auto is_fatal = message.verbosity <= loguru::Verbosity_FATAL;
    if (is_fatal && was_printing_) {
      static_cast<void>(std::fputs(Text().c_str(), stderr));
    }

    const auto is_captured
      = message.verbosity <= max_verbosity_ && (!filter_ || filter_(message));
    if (is_captured) {
      messages_.push_back(std::string(message.prefix) + message.message);
    }

    if ((is_fatal || !is_captured) && was_printing_) {
      const auto line = std::string(message.preamble) + message.indentation
        + message.prefix + message.message + '\n';
      static_cast<void>(std::fputs(line.c_str(), stderr));
    }
  }

  std::string id_;
  loguru::Verbosity max_verbosity_;
  Predicate filter_;
  bool was_printing_;
  std::vector<std::string> messages_;
};

} // namespace oxygen::testing
