//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "SceneQueryTestBase.h"

#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/SceneQuery.h>
#include <Oxygen/Scene/Types/Traversal.h>
#include <Oxygen/Testing/GTest.h>

using oxygen::scene::ConstVisitedNode;
using oxygen::scene::SceneNode;
using oxygen::scene::testing::SceneQueryTestBase;

namespace {

//=== Batch Processing Test Fixture ===---------------------------------------//

class SceneQueryBatchTest : public SceneQueryTestBase {
protected:
  auto SetUp() -> void override
  {
    // Create game scene hierarchy suitable for batch testing
    CreateGameSceneHierarchy();
  }

  auto CreateGameSceneHierarchy() -> void
  {
    const auto json = std::string { GetGameSceneJson() };
    scene_ = GetFactory().CreateFromJson(json, "GameScene");
    ASSERT_NE(scene_, nullptr);
    CreateQuery();
  }

  static auto GetGameSceneJson() -> std::string_view
  {
    return R"({
        "metadata": {
          "name": "GameScene"
        },
        "nodes": [
          {
            "name": "Level1",
            "children": [
              {
                "name": "Player1",
                "flags": {"visible": true, "static": false},
                "children": [
                  {"name": "Weapon"},
                  {"name": "Shield"}
                ]
              },
              {
                "name": "Player2",
                "flags": {"visible": true, "static": false},
                "children": [
                  {"name": "Bow"},
                  {"name": "Quiver"}
                ]
              },
              {
                "name": "Enemies",
                "children": [
                  {"name": "Enemy1", "flags": {"visible": true}},
                  {"name": "Enemy2", "flags": {"visible": false}},
                  {"name": "Enemy3", "flags": {"visible": true}}
                ]
              },
              {
                "name": "Items",
                "children": [
                  {"name": "Potion1"},
                  {"name": "Potion2"},
                  {"name": "Key"}
                ]
              }
            ]
          },
          {
            "name": "UI",
            "flags": {"static": true},
            "children": [
              {"name": "MainMenu"},
              {"name": "HealthBar"},
              {"name": "Inventory"}
            ]
          }
        ]
      })";
  }
};

//=== Basic Batch Tests ===---------------------------------------------------//

//! Test: ExecuteBatch_WithSingleQuery_ExecutesCorrectly
//! Verifies that a single batch query executes correctly and finds the expected
//! node.
NOLINT_TEST_F(
  SceneQueryBatchTest, ExecuteBatch_WithSingleQuery_ExecutesCorrectly)
{
  // Arrange: Single query in batch mode
  std::optional<SceneNode> player; // Act: Execute single FindFirst in batch
  auto batch_result = query_->ExecuteBatch([&](const auto& q) {
    // Single query to find player node
    q.BatchFindFirst(player, NodeNameEquals("Player1"));
  });

  // Assert: Should execute correctly and find player
  EXPECT_TRUE(batch_result);
  EXPECT_GT(batch_result.nodes_examined, 0);
  EXPECT_GT(batch_result.total_matches, 0);

  ASSERT_HAS_VALUE(player);
  EXPECT_EQ(player->GetName(), "Player1");
}

//! Ensures multiple batch operations are executed in a single traversal and all
//! results are correct.
NOLINT_TEST_F(SceneQueryBatchTest,
  ExecuteBatch_WithMultipleQueries_ExecutesInSingleTraversal)
{ // Arrange: Multiple operations to batch
  std::optional<SceneNode> player;
  std::vector<SceneNode> enemies;
  std::optional<size_t> enemies_count;
  std::optional<bool> has_ui; // Act: Execute multiple queries in single batch
  auto batch_result = query_->ExecuteBatch([&](const auto& q) {
    q.BatchFindFirst(player, NodeNameEquals("Player1"));
    q.BatchCollect(enemies, NodeNameStartsWith("Enemy"));
    q.BatchCount(enemies_count, NodeNameStartsWith("Enemy"));
    q.BatchAny(has_ui, NodeNameEquals("UI"));
  });

  // Assert: All operations should complete in single traversal
  EXPECT_TRUE(batch_result);
  EXPECT_GT(batch_result.nodes_examined, 0);
  EXPECT_GT(batch_result.total_matches, 0);
  EXPECT_EQ(batch_result.operation_results.size(), 4); // 4 operations
  // Verify individual results from reference variables
  ASSERT_HAS_VALUE(player);
  EXPECT_EQ(player->GetName(), "Player1");

  EXPECT_EQ(enemies.size(), 3); // Enemy1, Enemy2, Enemy3

  ASSERT_HAS_VALUE(has_ui);
  EXPECT_TRUE(*has_ui);
  // Verify operation metadata is available in batch_result.operation_results
  EXPECT_TRUE(batch_result.operation_results[0]);
  EXPECT_TRUE(batch_result.operation_results[1]);
  EXPECT_TRUE(batch_result.operation_results[2]);
  EXPECT_TRUE(batch_result.operation_results[3]);
}

//! Validates that a mix of batch operations aggregates results as expected.
NOLINT_TEST_F(SceneQueryBatchTest,
  ExecuteBatch_WithMixedOperations_AggregatesResultsCorrectly)
{
  // Arrange: Mix of FindFirst, Collect, Count, Any operations
  std::optional<SceneNode> level1;
  std::vector<SceneNode> potions;
  std::vector<SceneNode> ui_elements;
  std::optional<bool> has_static;
  std::optional<size_t> visible_count;

  // Act: Execute mixed batch operations
  auto batch_result = query_->ExecuteBatch([&](const auto& q) {
    q.BatchFindFirst(level1, NodeNameEquals("Level1"));
    q.BatchCollect(potions, NodeNameStartsWith("Potion"));
    q.BatchCollect(ui_elements, [](const ConstVisitedNode& visited) {
      if (!visited.node_impl) {
        return false;
      }
      auto parent = visited.node_impl->AsGraphNode().GetParent();
      return parent.IsValid(); // Has parent check
    });
    q.BatchCount(visible_count, NodeIsVisible());
    q.BatchAny(has_static, NodeIsStatic());
  });

  // Assert: Batch should aggregate all results correctly
  EXPECT_TRUE(batch_result);
  EXPECT_EQ(batch_result.operation_results.size(), 5); // 5 operations
  // Check operation metadata from batch_result
  auto visible_count_op = batch_result.operation_results[3]; // Count operation
  EXPECT_TRUE(visible_count_op);
  EXPECT_TRUE(visible_count.has_value());

  // Total matches should be sum of all individual matches from user variables
  std::size_t expected_total = 0;
  if (level1.has_value()) {
    expected_total += 1;
  }
  expected_total += potions.size();
  expected_total += ui_elements.size();
  expected_total
    += visible_count_op.nodes_matched; // Use nodes_matched for count
  if (has_static.has_value() && *has_static) {
    expected_total += 1;
  }

  EXPECT_EQ(batch_result.total_matches, expected_total);
}

//! Checks that batch processing terminates early when all operations complete.
NOLINT_TEST_F(
  SceneQueryBatchTest, ExecuteBatch_WithEarlyTermination_StopsWhenAllComplete)
{
  // Arrange: Operations that should terminate early
  std::optional<SceneNode> first_node;
  std::optional<bool>
    any_node; // Act: Execute batch with early termination operations
  auto batch_result = query_->ExecuteBatch([&](const auto& q) {
    q.BatchFindFirst(first_node, [](const ConstVisitedNode&) {
      return true;
    }); // Should find first immediately
    q.BatchAny(any_node, [](const ConstVisitedNode&) {
      return true;
    }); // Should find any immediately
  });

  // Assert: Should complete with early termination
  EXPECT_TRUE(batch_result);
  EXPECT_GT(batch_result.nodes_examined, 0);

  ASSERT_HAS_VALUE(first_node);
  ASSERT_HAS_VALUE(any_node);
  EXPECT_TRUE(*any_node);
}

//! Verifies batch query performance and correctness on a large scene hierarchy.
NOLINT_TEST_F(SceneQueryBatchTest, ExecuteBatch_WithLargeHierarchy_ScalesWell)
{
  // Arrange: Create very large hierarchy
  CreateForestScene(50, 20); // 50 roots with 20 children = 1000+ nodes
  CreateQuery();
  std::vector<SceneNode> all_nodes;
  std::vector<SceneNode> root_nodes;
  std::optional<size_t> count;

  // Act: Execute complex batch on large hierarchy
  auto batch_result = query_->ExecuteBatch([&](const auto& q) {
    q.BatchCollect(all_nodes, [](const ConstVisitedNode&) { return true; });
    q.BatchCollect(root_nodes, NodeNameStartsWith("Root"));
    q.BatchCount(count, [](const ConstVisitedNode&) { return true; });
  });
  // Assert: Should handle large hierarchy efficiently
  EXPECT_TRUE(batch_result);
  EXPECT_GT(batch_result.nodes_examined, 1000);
  EXPECT_GT(all_nodes.size(), 1000);
  EXPECT_EQ(root_nodes.size(), 50);
  // Get count operation metadata from batch_result
  auto total_count_op = batch_result.operation_results[2]; // Count operation
  EXPECT_EQ(
    total_count_op.nodes_matched, all_nodes.size()); // Compare nodes_matched
}

//! Confirms that batch result aggregation matches the sum of all individual
//! results.
NOLINT_TEST_F(
  SceneQueryBatchTest, ExecuteBatch_ResultAggregation_CalculatesCorrectly)
{
  // Arrange: Specific operations with known results
  std::vector<SceneNode> enemies;
  std::vector<SceneNode> potions;
  std::optional<SceneNode> player;
  std::optional<SceneNode> ui; // Act: Execute batch with predictable results
  auto batch_result = query_->ExecuteBatch([&](const auto& q) {
    q.BatchCollect(enemies, NodeNameStartsWith("Enemy")); // Should find 3
    q.BatchCollect(potions, NodeNameStartsWith("Potion")); // Should find 2
    q.BatchFindFirst(player, NodeNameEquals("Player1")); // Should find 1
    q.BatchFindFirst(ui, NodeNameEquals("UI")); // Should find 1
  });

  // Assert: Aggregation should be correct
  EXPECT_TRUE(batch_result);

  std::size_t expected_total = enemies.size() + potions.size();
  if (player.has_value()) {
    expected_total += 1;
  }
  if (ui.has_value()) {
    expected_total += 1;
  }

  EXPECT_EQ(batch_result.total_matches, expected_total);
  EXPECT_EQ(enemies.size(), 3);
  EXPECT_EQ(potions.size(), 2);
  ASSERT_HAS_VALUE(player);
  ASSERT_HAS_VALUE(ui);
}

//=== Batch Edge Cases and Error Handling ====================================//

//! Ensures that executing an empty batch completes successfully with zero
//! results.
NOLINT_TEST_F(
  SceneQueryBatchTest, ExecuteBatch_WithEmptyBatch_CompletesSuccessfully)
{
  // Arrange: Empty batch operation

  // Act: Execute empty batch
  auto batch_result = query_->ExecuteBatch([&](const auto& /*q*/) {
    // No operations
  });

  // Assert: Should complete successfully with zero results
  EXPECT_TRUE(batch_result);
  EXPECT_EQ(batch_result.total_matches, 0);
  EXPECT_GE(batch_result.nodes_examined, 0); // May still examine some nodes
}

//! Batch with only count operations returns correct counts and metadata.
NOLINT_TEST_F(
  SceneQueryBatchTest, ExecuteBatch_WithOnlyCountOperations_WorksCorrectly)
{
  // Arrange: Batch with only count operations
  std::optional<size_t> all_count;
  std::optional<size_t> enemies_count;
  std::optional<size_t> visible_count;

  // Act: Execute count-only batch
  auto batch_result = query_->ExecuteBatch([&](const auto& q) {
    q.BatchCount(all_count, [](const ConstVisitedNode&) { return true; });
    q.BatchCount(enemies_count, NodeNameStartsWith("Enemy"));
    q.BatchCount(visible_count, NodeIsVisible());
  });

  // Assert: Should work correctly
  EXPECT_TRUE(batch_result);
  EXPECT_EQ(batch_result.operation_results.size(), 3); // 3 count operations
  // Check individual count operation metadata from batch_result
  auto all_count_op = batch_result.operation_results[0];
  auto enemy_count_op = batch_result.operation_results[1];
  auto visible_count_op = batch_result.operation_results[2];

  EXPECT_GT(all_count_op.nodes_matched, 0);
  EXPECT_EQ(enemy_count_op.nodes_matched, 3);

  // Total matches should be sum of all counts
  EXPECT_EQ(batch_result.total_matches,
    all_count_op.nodes_matched + enemy_count_op.nodes_matched
      + visible_count_op.nodes_matched);
}

//! A batch cannot run inside another batch. All outputs outlive both batches,
//! so that only the guard can end the process.
NOLINT_TEST_F(SceneQueryBatchTest, ExecuteBatch_InsideAnotherBatch_Aborts)
{
  std::optional<SceneNode> outer;
  std::optional<SceneNode> inner;
  const auto run_nested = [&] -> void {
    (void)query_->ExecuteBatch([&](const auto& q) -> void {
      q.BatchFindFirst(outer, NodeNameEquals("Player1"));
      (void)q.ExecuteBatch([&](const auto& nested) -> void {
        nested.BatchFindFirst(inner, NodeNameEquals("Enemy1"));
      });
    });
  };

  EXPECT_DEATH(run_nested(), ".*");
}

//! The queries of a batch are fixed once it runs.
NOLINT_TEST_F(SceneQueryBatchTest, BatchCount_WhileTheBatchRuns_Aborts)
{
  std::optional<bool> any;
  std::optional<size_t> late;
  const auto add_late = [&] -> void {
    (void)query_->ExecuteBatch([&](const auto& q) -> void {
      q.BatchAny(any, [&](const ConstVisitedNode& /*visited*/) -> bool {
        q.BatchCount(late, NodeIsVisible());
        return true;
      });
    });
  };

  EXPECT_DEATH(add_late(), ".*");
}

//! A query that fails after some matches gives no answer, because a partial one
//! looks like a right one. The other queries of the batch are not disturbed.
NOLINT_TEST_F(
  SceneQueryBatchTest, ExecuteBatch_QueryFails_OnlyThatOneHasNoAnswer)
{
  constexpr int kFailingVisit = 3;
  int count_visits = 0;
  int any_visits = 0;
  std::optional<size_t> failed_count;
  std::optional<bool> failed_any;
  std::optional<size_t> enemy_count;
  std::optional<SceneNode> player;

  const auto batch = query_->ExecuteBatch([&](const auto& q) -> void {
    q.BatchCount(failed_count, [&](const ConstVisitedNode&) -> bool {
      if (++count_visits == kFailingVisit) {
        throw std::runtime_error("count");
      }
      return true;
    });
    q.BatchAny(failed_any, [&](const ConstVisitedNode&) -> bool {
      if (++any_visits == kFailingVisit) {
        throw std::runtime_error("any");
      }
      return false;
    });
    q.BatchCount(enemy_count, NodeNameStartsWith("Enemy"));
    q.BatchFindFirst(player, NodeNameEquals("Player2"));
  });

  EXPECT_FALSE(batch);
  EXPECT_FALSE(failed_count.has_value());
  EXPECT_FALSE(failed_any.has_value());
  EXPECT_EQ(count_visits, kFailingVisit);
  EXPECT_EQ(any_visits, kFailingVisit);
  ASSERT_HAS_VALUE(enemy_count);
  EXPECT_EQ(*enemy_count, 3);
  ASSERT_HAS_VALUE(player);
  EXPECT_EQ(player->GetName(), "Player2");

  ASSERT_EQ(batch.operation_results.size(), 4);
  EXPECT_FALSE(batch.operation_results[0]);
  EXPECT_FALSE(batch.operation_results[1]);
  EXPECT_TRUE(batch.operation_results[2]);
  EXPECT_TRUE(batch.operation_results[3]);
}

//! The traversal ends at the node that completes the last query, and a query
//! sees no node after its own answer.
NOLINT_TEST_F(SceneQueryBatchTest, ExecuteBatch_AllAnswered_StopsAtThatNode)
{
  int find_visits = 0;
  int any_visits = 0;
  std::optional<SceneNode> found;
  std::optional<bool> any;

  const auto batch = query_->ExecuteBatch([&](const auto& q) -> void {
    q.BatchFindFirst(found,
      [&](const ConstVisitedNode&) -> bool { return ++find_visits == 2; });
    q.BatchAny(
      any, [&](const ConstVisitedNode&) -> bool { return ++any_visits == 5; });
  });

  EXPECT_TRUE(batch);
  EXPECT_EQ(find_visits, 2);
  EXPECT_EQ(any_visits, 5);
  EXPECT_EQ(batch.nodes_examined, 5);
  EXPECT_TRUE(found.has_value());
  ASSERT_HAS_VALUE(any);
  EXPECT_TRUE(*any);
}

//! An empty scene is a complete answer, not a missing one.
NOLINT_TEST_F(SceneQueryBatchTest, ExecuteBatch_EmptyScene_AnswersNothingFound)
{
  CreateEmptyScene();
  CreateQuery();
  std::optional<SceneNode> found;
  std::vector<SceneNode> nodes;
  std::optional<size_t> count;
  std::optional<bool> any;

  const auto batch = query_->ExecuteBatch([&](const auto& q) -> void {
    q.BatchFindFirst(found, NodeIsVisible());
    q.BatchCollect(nodes, NodeIsVisible());
    q.BatchCount(count, NodeIsVisible());
    q.BatchAny(any, NodeIsVisible());
  });

  EXPECT_TRUE(batch);
  EXPECT_EQ(batch.nodes_examined, 0);
  EXPECT_FALSE(found.has_value());
  EXPECT_TRUE(nodes.empty());
  ASSERT_HAS_VALUE(count);
  EXPECT_EQ(*count, 0);
  ASSERT_HAS_VALUE(any);
  EXPECT_FALSE(*any);
}

//! A batch gives the answers that its queries give one by one, in the whole
//! scene and in a scope.
NOLINT_TEST_F(
  SceneQueryBatchTest, ExecuteBatch_AnyScope_AnswersLikeSingleQueries)
{
  const auto names = [](const std::vector<SceneNode>& nodes) {
    std::vector<std::string> result;
    result.reserve(nodes.size());
    for (const auto& node : nodes) {
      result.emplace_back(node.GetName());
    }
    return result;
  };
  const auto compare = [&] -> void {
    std::optional<SceneNode> found;
    std::optional<SceneNode> batch_found;
    std::vector<SceneNode> nodes;
    std::vector<SceneNode> batch_nodes;
    std::optional<size_t> count;
    std::optional<size_t> batch_count;
    std::optional<bool> any;
    std::optional<bool> batch_any;
    const auto everything
      = [](const ConstVisitedNode&) -> bool { return true; };
    const auto potion = NodeNameStartsWith("Potion");

    EXPECT_TRUE(query_->FindFirst(found, potion));
    EXPECT_TRUE(query_->Collect(nodes, everything));
    EXPECT_TRUE(query_->Count(count, potion));
    EXPECT_TRUE(query_->Any(any, NodeNameEquals("UI")));
    EXPECT_TRUE(query_->ExecuteBatch([&](const auto& q) -> void {
      q.BatchFindFirst(batch_found, potion);
      q.BatchCollect(batch_nodes, everything);
      q.BatchCount(batch_count, potion);
      q.BatchAny(batch_any, NodeNameEquals("UI"));
    }));

    ASSERT_HAS_VALUE(found);
    ASSERT_HAS_VALUE(batch_found);
    EXPECT_EQ(batch_found->GetHandle(), found->GetHandle());
    EXPECT_EQ(names(batch_nodes), names(nodes));
    EXPECT_EQ(batch_count, count);
    EXPECT_EQ(batch_any, any);
  };

  {
    SCOPED_TRACE("whole scene");
    compare();
  }

  std::optional<SceneNode> items;
  EXPECT_TRUE(query_->FindFirst(items, NodeNameEquals("Items")));
  ASSERT_HAS_VALUE(items);
  query_->AddToTraversalScope(*items);
  {
    SCOPED_TRACE("scope of one hierarchy");
    compare();
  }
}

//! A batch function that throws fails its batch, and the query stays usable.
NOLINT_TEST_F(
  SceneQueryBatchTest, ExecuteBatch_BatchFunctionThrows_FailsAndRecovers)
{
  EXPECT_FALSE(query_->ExecuteBatch([](const auto& /*q*/) -> void {
    throw std::runtime_error("batch function");
  }));

  std::optional<size_t> enemies;
  EXPECT_TRUE(query_->ExecuteBatch([&](const auto& q) -> void {
    q.BatchCount(enemies, NodeNameStartsWith("Enemy"));
  }));
  ASSERT_HAS_VALUE(enemies);
  EXPECT_EQ(*enemies, 3);
}

//! Ensures that if a predicate throws an exception during batch execution, the
//! error is reported in the BatchResult and the exception does not propagate.
NOLINT_TEST_F(
  SceneQueryBatchTest, ExecuteBatch_WithPredicateThrows_ExceptionHandled)
{
  // Arrange: Prepare a batch with a throwing predicate
  std::optional<size_t> count_result;

  // Act: Execute batch with a throwing predicate
  auto batch_result = query_->ExecuteBatch([&](const auto& q) {
    q.BatchCount(count_result, [](const ConstVisitedNode&) -> bool {
      throw std::runtime_error("Predicate exception");
    });
  });

  // Assert: BatchResult should indicate failure, error message should be
  // present
  EXPECT_FALSE(batch_result);
  ASSERT_EQ(batch_result.operation_results.size(), 1);
  EXPECT_FALSE(batch_result.operation_results[0]);
  const auto& error = batch_result.operation_results[0].error_message;
  ASSERT_HAS_VALUE(error);
  EXPECT_EQ(*error, "Predicate exception");
}

//! Ensures that if the container throws during batch collect, the error is
//! reported in the BatchResult and the exception does not propagate.
NOLINT_TEST_F(
  SceneQueryBatchTest, ExecuteBatch_WithContainerThrows_ExceptionHandled)
{
  // Arrange: Custom container that throws on emplace_back
  struct ThrowingContainer {
    void emplace_back(const SceneNode& /*node*/)
    {
      throw std::runtime_error("Container exception");
    }
  };
  ThrowingContainer container;

  // Act: Execute batch with a container that throws
  auto batch_result = query_->ExecuteBatch([&](const auto& q) {
    q.BatchCollect(container, [](const ConstVisitedNode&) { return true; });
  });

  // Assert: BatchResult should indicate failure, error message should be
  // present
  EXPECT_FALSE(batch_result);
  ASSERT_EQ(batch_result.operation_results.size(), 1);
  EXPECT_FALSE(batch_result.operation_results[0]);
  const auto& error = batch_result.operation_results[0].error_message;
  ASSERT_HAS_VALUE(error);
  EXPECT_EQ(*error, "Container exception");
}

} // namespace
