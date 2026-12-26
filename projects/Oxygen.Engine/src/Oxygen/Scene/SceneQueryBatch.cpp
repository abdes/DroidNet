//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/Macros.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/SceneNodeImpl.h>
#include <Oxygen/Scene/SceneQuery.h>
#include <Oxygen/Scene/SceneTraversal.h>
#include <Oxygen/Scene/Types/Traversal.h>

using oxygen::scene::BatchResult;
using oxygen::scene::ConstVisitedNode;
using oxygen::scene::QueryResult;
using oxygen::scene::Scene;
using oxygen::scene::SceneNode;
using oxygen::scene::SceneQuery;
using oxygen::scene::SceneTraversal;
using oxygen::scene::TraversalOrder;
using oxygen::scene::VisitResult;

namespace oxygen::scene::detail {

//! Runs the queries of one batch over a single traversal of the scene.
/*!
 Every query sees each visited node, in traversal order, until it has its
 answer or fails. The traversal stops when no query needs more nodes. A query
 that fails does not disturb the others, and leaves no answer in its output.
*/
class BatchQueryExecutor {
public:
  using Predicate = SceneQuery::QueryPredicate;

  BatchQueryExecutor(
    std::weak_ptr<const Scene> scene, std::vector<SceneNode> traversal_scope)
    : scene_weak_(std::move(scene))
    , traversal_scope_(std::move(traversal_scope))
  {
  }

  ~BatchQueryExecutor() = default;

  OXYGEN_MAKE_NON_COPYABLE(BatchQueryExecutor)
  OXYGEN_MAKE_NON_MOVABLE(BatchQueryExecutor)

  //! Answers with the first match, and needs no node after it.
  auto FindFirst(std::optional<SceneNode>& output, Predicate predicate) -> void
  {
    Register({
      .name = "FindFirst",
      .predicate = std::move(predicate),
      .on_match = [this, &output](const ConstVisitedNode& visited) -> Progress {
        output.emplace(scene_weak_.lock(), visited.handle);
        return Progress::kDone;
      },
      .on_all_visited = {},
    });
  }

  //! Hands every match to the inserter.
  auto Collect(
    std::function<void(const SceneNode&)> inserter, Predicate predicate) -> void
  {
    Register({
      .name = "Collect",
      .predicate = std::move(predicate),
      .on_match = [this, inserter = std::move(inserter)](
                    const ConstVisitedNode& visited) -> Progress {
        inserter(SceneNode { scene_weak_.lock(), visited.handle });
        return Progress::kNeedsMore;
      },
      .on_all_visited = {},
    });
  }

  //! Answers once every node was seen: a partial count is not an answer.
  auto Count(std::optional<size_t>& output, Predicate predicate) -> void
  {
    Register({
      .name = "Count",
      .predicate = std::move(predicate),
      .on_match = [](const ConstVisitedNode& /*visited*/) -> Progress {
        return Progress::kNeedsMore;
      },
      .on_all_visited = [&output](const QueryResult& result) -> void {
        output = result.nodes_matched;
      },
    });
  }

  //! Answers `true` at the first match, and `false` once every node was seen.
  auto Any(std::optional<bool>& output, Predicate predicate) -> void
  {
    Register({
      .name = "Any",
      .predicate = std::move(predicate),
      .on_match = [&output](const ConstVisitedNode& /*visited*/) -> Progress {
        output = true;
        return Progress::kDone;
      },
      .on_all_visited
      = [&output](const QueryResult& /*result*/) -> void { output = false; },
    });
  }

  //! Closes the registration and runs the queries.
  auto Execute(const SceneTraversal<const Scene>& traversal) -> BatchResult
  {
    registration_open_ = false;
    if (operations_.empty()) {
      return {};
    }

    try {
      Traverse(traversal);
    } catch (const std::exception& ex) {
      FailUnfinished(ex.what());
    } catch (...) {
      FailUnfinished("unknown exception");
    }

    for (auto& operation : operations_) {
      if (!operation.done && operation.on_all_visited) {
        operation.on_all_visited(operation.result);
      }
    }
    return TakeResult();
  }

private:
  enum class Progress : uint8_t { kNeedsMore, kDone };

  struct Operation {
    const char* name;
    Predicate predicate;
    std::function<Progress(const ConstVisitedNode&)> on_match;
    //! Gives the answer that only a complete traversal can give.
    std::function<void(const QueryResult&)> on_all_visited;
    QueryResult result {};
    bool done { false };
  };

  auto Register(Operation operation) -> void
  {
    CHECK_F(registration_open_, "a batch takes no query once it runs");
    operations_.push_back(std::move(operation));
  }

  auto Traverse(const SceneTraversal<const Scene>& traversal) -> void
  {
    const auto visitor = [this](const ConstVisitedNode& visited,
                           const bool /*dry_run*/) -> VisitResult {
      return Visit(visited) == Progress::kDone ? VisitResult::kStop
                                               : VisitResult::kContinue;
    };
    if (traversal_scope_.empty()) {
      (void)traversal.Traverse(visitor, TraversalOrder::kPreOrder);
    } else {
      (void)traversal.TraverseHierarchies(
        traversal_scope_, visitor, TraversalOrder::kPreOrder);
    }
  }

  //! Shows a node to the queries that still need one. Returns `kDone` when no
  //! query needs another.
  auto Visit(const ConstVisitedNode& visited) -> Progress
  {
    auto progress = Progress::kDone;
    for (auto& operation : operations_) {
      if (operation.done) {
        continue;
      }
      ++operation.result.nodes_examined;
      try {
        if (operation.predicate(visited)) {
          ++operation.result.nodes_matched;
          operation.done = operation.on_match(visited) == Progress::kDone;
        }
      } catch (const std::exception& ex) {
        Fail(operation, ex.what());
      } catch (...) {
        Fail(operation, "unknown exception");
      }
      if (!operation.done) {
        progress = Progress::kNeedsMore;
      }
    }
    return progress;
  }

  static auto Fail(Operation& operation, const char* reason) -> void
  {
    LOG_F(ERROR, "batch {} failed: {}", operation.name, reason);
    operation.result.error_message = reason;
    operation.done = true;
  }

  auto FailUnfinished(const char* reason) -> void
  {
    for (auto& operation : operations_) {
      if (!operation.done) {
        Fail(operation, reason);
      }
    }
  }

  auto TakeResult() -> BatchResult
  {
    BatchResult batch;
    batch.operation_results.reserve(operations_.size());
    for (auto& operation : operations_) {
      batch.nodes_examined
        = (std::max)(batch.nodes_examined, operation.result.nodes_examined);
      batch.total_matches += operation.result.nodes_matched;
      batch.success = batch.success && static_cast<bool>(operation.result);
      batch.operation_results.push_back(std::move(operation.result));
    }
    return batch;
  }

  std::weak_ptr<const Scene> scene_weak_;
  std::vector<SceneNode> traversal_scope_;
  std::vector<Operation> operations_;
  bool registration_open_ { true };
};

} // namespace oxygen::scene::detail

//=== Batch Implementation Methods ===----------------------------------------//

using oxygen::scene::detail::BatchQueryExecutor;

/*!
 Lets the batch function register its queries, then answers all of them in one
 traversal of the current scope. An exception never leaves this function: it is
 logged, and the batch reports a failure.

 @param batch_func Function that registers the queries of the batch
 @return Aggregated metrics, and the result of each query in the order of their
 registration

 @see BatchQueryExecutor for how the queries share the traversal
*/
auto SceneQuery::ExecuteBatchImpl(
  const std::function<void(const SceneQuery&)>& batch_func) const noexcept
  -> BatchResult
{
  CHECK_F(!IsBatchActive(), "a batch cannot run inside another batch");

  try {
    const auto scene = scene_weak_.lock();
    if (!scene) {
      LOG_F(WARNING, "scene is no longer valid -> cannot execute batch");
      return BatchResult { .success = false };
    }

    BatchQueryExecutor executor(scene_weak_, traversal_scope_);
    batch_coordinator_ = &executor;
    batch_func(*this);
    auto result = executor.Execute(SceneTraversal<const Scene>(scene));
    batch_coordinator_ = nullptr;
    return result;
  } catch (const std::exception& ex) {
    LOG_F(ERROR, "batch failed: {}", ex.what());
  } catch (...) {
    LOG_F(ERROR, "batch failed: unknown exception");
  }
  batch_coordinator_ = nullptr;
  return BatchResult { .success = false };
}

/*!
 Forwards FindFirst operation registration to the active batch coordinator.

 @param result Reference to receive the first matching node
 @param predicate Function to test each node during traversal
 @note Only valid during ExecuteBatch execution
 @see BatchQueryExecutor::FindFirst for implementation details
*/
auto SceneQuery::BatchFindFirstImpl(std::optional<SceneNode>& result,
  const std::function<bool(const ConstVisitedNode&)>& predicate) const noexcept
  -> void
{
  // Register with batch coordinator using reference output
  batch_coordinator_->FindFirst(result, predicate);
}

/*!
 Forwards Collect operation registration to the active batch coordinator.

 @param inserter Function to add matching nodes to user's container
 @param predicate Function to test each node during traversal
 @note Only valid during ExecuteBatch execution
 @see BatchQueryExecutor::Collect for implementation details
*/
auto SceneQuery::BatchCollectImpl(
  std::function<void(const SceneNode&)> inserter,
  const std::function<bool(const ConstVisitedNode&)>& predicate) const noexcept
  -> void
{
  // Register with batch coordinator using inserter function
  batch_coordinator_->Collect(std::move(inserter), predicate);
}

/*!
 Forwards Count operation registration to the active batch coordinator.

 @param result Reference to receive the final count
 @param predicate Function to test each node during traversal
 @note Only valid during ExecuteBatch execution
 @see BatchQueryExecutor::Count for implementation details
*/
auto SceneQuery::BatchCountImpl(std::optional<size_t>& result,
  const std::function<bool(const ConstVisitedNode&)>& predicate) const noexcept
  -> void
{
  // Register with batch coordinator - results go into BatchResult
  batch_coordinator_->Count(result, predicate);
}

/*!
 Forwards Any operation registration to the active batch coordinator.

 @param result Reference to receive the existence result
 @param predicate Function to test each node during traversal
 @note Only valid during ExecuteBatch execution
 @see BatchQueryExecutor::Any for implementation details
*/
auto SceneQuery::BatchAnyImpl(std::optional<bool>& result,
  const std::function<bool(const ConstVisitedNode&)>& predicate) const noexcept
  -> void
{
  // Register with batch coordinator using reference output
  batch_coordinator_->Any(result, predicate);
}
