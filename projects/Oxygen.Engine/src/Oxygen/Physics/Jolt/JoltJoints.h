//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Jolt/Jolt.h> // IWYU pragma: keep (must always be first)

#include <cstdint>
#include <mutex>
#include <unordered_map>

#include <Jolt/Core/Reference.h>
#include <Jolt/Physics/Constraints/TwoBodyConstraint.h>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Physics/System/IJointApi.h>

namespace oxygen::physics::jolt {

class JoltWorld;

//! Jolt implementation of the joint domain.
class JoltJoints final : public system::IJointApi {
public:
  explicit JoltJoints(JoltWorld& world);
  ~JoltJoints() override = default;

  OXYGEN_MAKE_NON_COPYABLE(JoltJoints)
  OXYGEN_MAKE_NON_MOVABLE(JoltJoints)

  auto CreateJoint(WorldId world_id, const joint::JointDesc& desc)
    -> PhysicsResult<JointId> override;
  auto DestroyJoint(WorldId world_id, JointId joint_id)
    -> PhysicsResult<void> override;
  auto SetJointEnabled(WorldId world_id, JointId joint_id, bool enabled)
    -> PhysicsResult<void> override;

private:
  struct JointState final {
    WorldId world_id { kInvalidWorldId };
    BodyId body_a { kInvalidBodyId };
    BodyId body_b { kInvalidBodyId };
    JPH::Ref<JPH::TwoBodyConstraint> constraint;
  };

  //! Whether both bodies are there. A joint goes with either of them, and the
  //! world has removed its constraint then.
  [[nodiscard]] auto HasBothBodies(const JointState& joint) const -> bool;
  //! Forgets the joints that went with a body. Call with `mutex_` held.
  auto ForgetJointsWithoutBodies() -> void;
  //! The constraint of a joint that is still there, or null. Call with `mutex_`
  //! held.
  [[nodiscard]] auto FindConstraint(WorldId world_id, JointId joint_id)
    -> JPH::Ref<JPH::TwoBodyConstraint>;

  observer_ptr<JoltWorld> world_;
  mutable std::mutex mutex_;
  uint32_t next_joint_id_ { 1U };
  std::unordered_map<JointId, JointState> joints_;
};

} // namespace oxygen::physics::jolt
