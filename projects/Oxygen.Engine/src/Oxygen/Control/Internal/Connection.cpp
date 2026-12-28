//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <chrono>
#include <string>
#include <system_error>
#include <tuple>
#include <utility>

#include <asio/buffer.hpp>
#include <asio/error.hpp>
#include <asio/io_context.hpp>
#include <asio/ip/tcp.hpp>
#include <asio/read_until.hpp>
#include <asio/steady_timer.hpp>
#include <asio/write.hpp>
#include <nlohmann/json.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Control/Internal/Connection.h>
#include <Oxygen/OxCo/Algorithms.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/asio.h>

namespace oxygen::control::internal {

Connection::Connection(asio::io_context& io)
  : socket_(io)
{
}

auto Connection::ReadLine() -> co::Co<Result<std::string, ReadProblem>>
{
  for (;;) {
    const auto [error, length] = co_await asio::async_read_until(socket_,
      asio::dynamic_buffer(pending_, kMaxLineBytes), '\n',
      co::asio_nothrow_awaitable);
    if (error == asio::error::not_found) {
      // The buffer is full, and the line has not ended.
      co_return Err(ReadProblem::kTooLong);
    }
    if (error) {
      co_return Err(ReadProblem::kClosed);
    }
    auto line = pending_.substr(0U, length - 1U);
    pending_.erase(0U, length);
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    if (!line.empty()) {
      co_return Ok(std::move(line));
    }
  }
}

auto Connection::Send(const nlohmann::json& message) -> void
{
  if (closed_) {
    return;
  }
  // Text of the program may not be UTF-8; what is not is replaced.
  outbox_.push_back(
    message.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace)
    + '\n');
  outbox_ready_.UnParkAll();
}

auto Connection::WriteLoop() -> co::Co<>
{
  for (;;) {
    while (outbox_.empty()) {
      co_await outbox_ready_.Park();
    }
    // A line stays in the outbox until it is sent: an empty outbox has nothing
    // more to send.
    const auto [error, written] = co_await asio::async_write(
      socket_, asio::buffer(outbox_.front()), co::asio_nothrow_awaitable);
    if (error) {
      closed_ = true;
      outbox_drained_.UnParkAll();
      co_return;
    }
    outbox_.pop_front();
    if (outbox_.empty()) {
      outbox_drained_.UnParkAll();
    }
  }
}

auto Connection::Drain() -> co::Co<>
{
  while (!outbox_.empty() && !closed_) {
    co_await outbox_drained_.Park();
  }
}

auto Connection::SendLast(const nlohmann::json& message,
  const std::chrono::milliseconds limit) -> co::Co<>
{
  Send(message);
  auto timer = asio::steady_timer(socket_.get_executor(), limit);
  static_cast<void>(co_await co::AnyOf(
    [this] -> co::Co<> {
      co_await Drain();
      // Closing a socket with unread input resets the connection, and the
      // client may lose the message: read what is still coming.
      auto error = std::error_code {};
      if (socket_.shutdown(asio::ip::tcp::socket::shutdown_send, error)) {
        co_return;
      }
      auto rest = std::array<char, 4096U> {};
      while (!error) {
        std::tie(error, std::ignore) = co_await socket_.async_read_some(
          asio::buffer(rest), co::asio_nothrow_awaitable);
      }
    },
    timer.async_wait(co::asio_nothrow_awaitable)));
}

auto Connection::Close() -> void
{
  closed_ = true;
  outbox_drained_.UnParkAll();
  auto error = std::error_code {};
  if (socket_.close(error)) {
    DLOG_F(1, "control server: closing a socket failed: {}", error.message());
  }
}

} // namespace oxygen::control::internal
