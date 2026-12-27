//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <memory>
#include <string>
#include <vector>

#include "./Scene_traversal_test.h"

#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/Types/Traversal.h>
#include <Oxygen/Testing/GTest.h>

using oxygen::scene::TraversalOrder;

using oxygen::scene::testing::SceneTraversalBasicTest;

namespace {

//==============================================================================
// Basic Traversal Functionality Tests
//
//     root
//    /    \
//   A      B
//  / \    /
// C   D  E
//==============================================================================

//! Tests that traversing an empty scene visits no nodes.
NOLINT_TEST_F(SceneTraversalBasicTest, EmptySceneTraversal)
{
  // Arrange: Clear the scene to make it empty
  scene_ = std::make_shared<oxygen::scene::Scene>("empty");

  // Act: Traverse the empty scene
  const auto result = GetTraversal().Traverse(CreateTrackingVisitor());
  // Assert: No nodes should be visited
  TRACE_GCHECK_F(ExpectTraversalResult(result, 0, 0, true), "empty-result");
  EXPECT_TRUE(visit_order_.empty());
}

//! Tests that traversing a scene with a single node visits only that node.
NOLINT_TEST_F(SceneTraversalBasicTest, SingleNodeTraversal)
{
  // Arrange: Clear scene and create a single node
  scene_ = std::make_shared<oxygen::scene::Scene>("empty");
  auto single_node = CreateNode("single");

  // Act: Traverse the scene with one node
  const auto result = GetTraversal().Traverse(CreateTrackingVisitor());
  // Assert: Single node should be visited
  TRACE_GCHECK_F(ExpectTraversalResult(result, 1, 0, true), "single-result");
  TRACE_GCHECK_F(ExpectVisitedNodes({ "single" }), "single-order");
}

} // namespace
