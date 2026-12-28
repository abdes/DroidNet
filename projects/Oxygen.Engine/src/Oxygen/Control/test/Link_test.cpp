//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdlib>

#include <Oxygen/Composition/Typed.h>
#include <Oxygen/Control/CommandDispatchModule.h>
#include <Oxygen/Control/CommandDispatcher.h>
#include <Oxygen/Control/ControlServer.h>
#include <Oxygen/Control/EventLog.h>

auto main(int /*argc*/, char** /*argv*/) -> int
{
  const oxygen::control::ControlServerConfig config { .application = "link" };
  oxygen::control::EventLog events;
  events.Publish("lifecycle", { { "application", config.application } });

  const auto batch = events.Since(oxygen::control::EventNumber {});
  const auto has_types = oxygen::control::CommandDispatchModule::ClassTypeId()
    != oxygen::kInvalidTypeId;
  return batch.events.size() == 1U && has_types ? EXIT_SUCCESS : EXIT_FAILURE;
}
