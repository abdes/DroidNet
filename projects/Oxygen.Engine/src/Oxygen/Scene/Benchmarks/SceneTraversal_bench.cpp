#include <cassert>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include <benchmark/benchmark.h>
#include <glm/ext/vector_float3.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneFlags.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/SceneTraversal.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Scene/Types/Traversal.h>

namespace oxygen::scene {

class SceneTraversalBenchmark : public benchmark::Fixture {
public:
  void SetUp(const benchmark::State& state) override
  {
    loguru::g_preamble_date = false;
    loguru::g_preamble_file = true;
    loguru::g_preamble_verbose = false;
    loguru::g_preamble_time = false;
    loguru::g_preamble_uptime = false;
    loguru::g_preamble_thread = true;
    loguru::g_preamble_header = false;
    loguru::g_global_verbosity = loguru::Verbosity_ERROR;
    loguru::g_colorlogtostderr = true;

    // Create test scene with different hierarchies based on benchmark
    // parameters
    const auto depth = static_cast<int>(state.range(0));
    const auto width = static_cast<int>(state.range(1));
    scene_ = std::make_shared<Scene>("BenchmarkScene");
    CreateTestHierarchy(depth, width);
  }

  void TearDown(const benchmark::State& /*state*/) override
  {
    scene_.reset();
    all_nodes_.clear();
  }

protected:
  // Helper: Create a scene node with proper flags (following functional test
  // pattern)
  [[nodiscard]] auto CreateRootNode(const std::string& name,
    const glm::vec3& position = { 0.0F, 0.0F, 0.0F }) const -> SceneNode
  {
    const auto flags = SceneNode::Flags {}
                         .SetFlag(SceneNodeFlags::kVisible,
                           SceneFlag {}.SetEffectiveValueBit(true))
                         .SetFlag(SceneNodeFlags::kStatic,
                           SceneFlag {}.SetEffectiveValueBit(false));
    auto node = scene_->CreateNode(name, flags);
    assert(node.IsValid());

    // Set transform if not default
    if (position != glm::vec3 { 0.0F, 0.0F, 0.0F }) {
      auto transform = node.GetTransform();
      transform.SetLocalPosition(position);
    }

    return node;
  }
  void CreateChildNodes(
    SceneNode& parent, const int remaining_depth, const int children_per_node)
  {
    if (remaining_depth <= 0) {
      return;
    }

    for (int i = 0; i < children_per_node; ++i) {
      auto child
        = scene_->CreateChildNode(parent, "child_" + std::to_string(i));
      if (!child.has_value()) {
        throw std::logic_error("the benchmark scene has no such parent");
      }
      child->GetTransform().SetLocalPosition(
        { static_cast<float>(i), static_cast<float>(remaining_depth), 0.0F });
      all_nodes_.push_back(*child);
      CreateChildNodes(*child, remaining_depth - 1, children_per_node);
    }
  }

  void CreateTestHierarchy(const int max_depth, const int children_per_node)
  {
    if (max_depth <= 0) {
      return;
    }

    // Create root nodes
    for (int i = 0; i < children_per_node; ++i) {
      auto root_node = CreateRootNode(
        "root_" + std::to_string(i), { static_cast<float>(i), 0.0F, 0.0F });

      all_nodes_.push_back(root_node);

      CreateChildNodes(root_node, max_depth - 1, children_per_node);
    }
  }

  //! Moves one node in every `one_in`, or none when it is zero.
  void MoveNodes(const std::size_t one_in)
  {
    if (one_in == 0U) {
      return;
    }
    constexpr auto kStep = glm::vec3 { 0.001F, 0.0F, 0.0F };
    for (std::size_t i = 0; i < all_nodes_.size(); i += one_in) {
      all_nodes_.at(i).GetTransform().Translate(kStep);
    }
  }

  std::shared_ptr<Scene> scene_; // NOLINT(*-non-private-*)
  std::vector<SceneNode> all_nodes_; // NOLINT(*-non-private-*)
};

// A walk over all nodes, as those do who look at each of them.
BENCHMARK_DEFINE_F(SceneTraversalBenchmark, TraverseAllNodes)(
  benchmark::State& state)
{
  int64_t total_visited_nodes = 0;
  for (auto _ : state) {
    auto result = SceneTraversal(scene_).Traverse(
      [](const auto& /*node*/, bool /*dry_run*/) -> VisitResult {
        return VisitResult::kContinue;
      });
    total_visited_nodes += static_cast<int64_t>(result.nodes_visited);
    benchmark::DoNotOptimize(result);
  }
  state.SetItemsProcessed(total_visited_nodes);
}

// The update of a frame in which some of the nodes moved.
BENCHMARK_DEFINE_F(SceneTraversalBenchmark, UpdateAfterMoves)(
  benchmark::State& state)
{
  const auto one_in = static_cast<std::size_t>(state.range(2));
  scene_->Update();
  for (auto _ : state) {
    state.PauseTiming();
    MoveNodes(one_in);
    state.ResumeTiming();
    scene_->Update();
  }
  state.counters["nodes"] = static_cast<double>(all_nodes_.size());
}

// Args format: { depth, width, one node in how many moved, 0 for none }
BENCHMARK_REGISTER_F(SceneTraversalBenchmark, TraverseAllNodes)
  ->Args({ 3, 4, 0 })
  ->Args({ 4, 6, 0 })
  ->Args({ 8, 2, 0 })
  ->Unit(benchmark::kMicrosecond);

BENCHMARK_REGISTER_F(SceneTraversalBenchmark, UpdateAfterMoves)
  ->Args({ 3, 4, 0 })
  ->Args({ 3, 4, 10 })
  ->Args({ 3, 4, 1 })
  ->Args({ 4, 6, 0 })
  ->Args({ 4, 6, 10 })
  ->Args({ 4, 6, 1 })
  ->Args({ 8, 2, 0 })
  ->Args({ 8, 2, 10 })
  ->Args({ 8, 2, 1 })
  ->Unit(benchmark::kMicrosecond);

} // namespace oxygen::scene
