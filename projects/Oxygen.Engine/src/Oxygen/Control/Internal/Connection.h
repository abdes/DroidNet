//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>

#include <asio/ip/tcp.hpp>
#include <nlohmann/json_fwd.hpp>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/ParkingLot.h>

namespace asio {
class io_context;
} // namespace asio

namespace oxygen::control::internal {

//! One message a line, over a socket.
/*!
 What is sent waits in an outbox, which `WriteLoop` writes. Whoever serves the
 connection runs that loop for as long as it is open.
*/
class Connection final {
public:
  static constexpr auto kMaxLineBytes = std::size_t { 1024U } * 1024U;

  enum class ReadProblem : uint8_t {
    //! The client has closed the connection, or it broke.
    kClosed,
    //! The line is longer than `kMaxLineBytes`.
    kTooLong,
  };

  explicit Connection(asio::io_context& io);
  ~Connection() = default;

  OXYGEN_MAKE_NON_COPYABLE(Connection)
  OXYGEN_MAKE_NON_MOVABLE(Connection)

  //! The socket, for the acceptor.
  [[nodiscard]] auto Socket() noexcept -> asio::ip::tcp::socket&
  {
    return socket_;
  }

  //! The next line that is not empty.
  [[nodiscard]] auto ReadLine() -> co::Co<Result<std::string, ReadProblem>>;

  //! Puts a message into the outbox; does nothing once closed.
  auto Send(const nlohmann::json& message) -> void;
  //! Writes the outbox, until the connection breaks or the task is cancelled.
  [[nodiscard]] auto WriteLoop() -> co::Co<>;
  //! Waits until the outbox has been sent, or the connection is closed.
  [[nodiscard]] auto Drain() -> co::Co<>;

  //! Sends a last message, and waits until the client can have read it, for at
  //! most `limit`.
  [[nodiscard]] auto SendLast(
    const nlohmann::json& message, std::chrono::milliseconds limit) -> co::Co<>;
  auto Close() -> void;

private:
  asio::ip::tcp::socket socket_;
  std::string pending_;
  std::deque<std::string> outbox_;
  co::ParkingLot outbox_ready_;
  //! Woken when the outbox has been sent, or the connection closed.
  co::ParkingLot outbox_drained_;
  bool closed_ { false };
};

} // namespace oxygen::control::internal
