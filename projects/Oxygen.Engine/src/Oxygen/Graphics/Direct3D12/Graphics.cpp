//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <Windows.h> // IWYU pragma: keep

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <functional>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <combaseapi.h>
#include <d3d12.h>
#include <dxgiformat.h>
#include <fmt/format.h>
#include <minwindef.h>
#include <nlohmann/json.hpp>
#include <winerror.h>
#include <winnt.h>
#include <wrl/client.h>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Windows/ComError.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Commands/Params.h>
#include <Oxygen/Composition/Component.h>
#include <Oxygen/Composition/ComponentMacros.h>
#include <Oxygen/Composition/Typed.h>
#include <Oxygen/Config/GraphicsConfig.h>
#include <Oxygen/Config/PathFinderConfig.h>
#include <Oxygen/Core/Bindless/Generated.BindlessAbi.h>
#include <Oxygen/Core/Types/ByteUnits.h>
#include <Oxygen/Core/Types/TextureSampling.h>
#include <Oxygen/Graphics/Common/AllocationBudget.h>
#include <Oxygen/Graphics/Common/AllocationBudgetTag.h>
#include <Oxygen/Graphics/Common/BackendModule.h>
#include <Oxygen/Graphics/Common/BackendObject.h>
#include <Oxygen/Graphics/Common/Buffer.h>
#include <Oxygen/Graphics/Common/CommandList.h>
#include <Oxygen/Graphics/Common/CommandQueue.h>
#include <Oxygen/Graphics/Common/CommandRecorder.h>
#include <Oxygen/Graphics/Common/DescriptorAllocator.h>
#include <Oxygen/Graphics/Common/FrameCaptureController.h>
#include <Oxygen/Graphics/Common/GraphicsCapabilities.h>
#include <Oxygen/Graphics/Common/ImGui/ImGuiGraphicsBackend.h>
#include <Oxygen/Graphics/Common/NativeObject.h>
#include <Oxygen/Graphics/Common/PipelineState.h>
#include <Oxygen/Graphics/Common/Queues.h>
#include <Oxygen/Graphics/Common/ReadbackManager.h>
#include <Oxygen/Graphics/Common/Shaders.h>
#include <Oxygen/Graphics/Common/Texture.h>
#include <Oxygen/Graphics/Common/TimestampQueryProvider.h>
#include <Oxygen/Graphics/Common/Types/DescriptorVisibility.h>
#include <Oxygen/Graphics/Common/Types/QueueRole.h>
#include <Oxygen/Graphics/Common/Types/ResourceViewType.h>
#include <Oxygen/Graphics/Direct3D12/Allocator/D3D12MemAlloc.h>
#include <Oxygen/Graphics/Direct3D12/Bindless/D3D12HeapAllocationStrategy.h>
#include <Oxygen/Graphics/Direct3D12/Bindless/DescriptorAllocator.h>
#include <Oxygen/Graphics/Direct3D12/Buffer.h>
#include <Oxygen/Graphics/Direct3D12/CommandList.h>
#include <Oxygen/Graphics/Direct3D12/CommandQueue.h>
#include <Oxygen/Graphics/Direct3D12/Detail/CompositionSurface.h>
#include <Oxygen/Graphics/Direct3D12/Detail/PipelineStateCache.h>
#include <Oxygen/Graphics/Direct3D12/Detail/Types.h>
#include <Oxygen/Graphics/Direct3D12/Detail/WindowSurface.h>
#include <Oxygen/Graphics/Direct3D12/Devices/DeviceFeatures.h>
#include <Oxygen/Graphics/Direct3D12/Devices/DeviceManager.h>
#include <Oxygen/Graphics/Direct3D12/Graphics.h>
#include <Oxygen/Graphics/Direct3D12/ImGui/ImGuiBackend.h>
#include <Oxygen/Graphics/Direct3D12/MemoryStatistics.h>
#include <Oxygen/Graphics/Direct3D12/NativeLifetime.h>
#include <Oxygen/Graphics/Direct3D12/PixFrameCaptureController.h>
#include <Oxygen/Graphics/Direct3D12/ReadbackManager.h>
#include <Oxygen/Graphics/Direct3D12/RenderDocFrameCaptureController.h>
#include <Oxygen/Graphics/Direct3D12/Shaders/EngineShaders.h>
#include <Oxygen/Graphics/Direct3D12/Texture.h>
#include <Oxygen/Graphics/Direct3D12/TimestampQueryBackend.h>
#include <Oxygen/Platform/Window.h>

//===----------------------------------------------------------------------===//
// Internal implementation of the graphics backend module API.
//===----------------------------------------------------------------------===//

namespace {

auto ParseFrameCaptureProvider(const std::string& value)
  -> oxygen::FrameCaptureProvider
{
  if (value == "none" || value == "off") {
    return oxygen::FrameCaptureProvider::kNone;
  }
  if (value == "renderdoc") {
    return oxygen::FrameCaptureProvider::kRenderDoc;
  }
  if (value == "pix") {
    return oxygen::FrameCaptureProvider::kPix;
  }

  throw std::runtime_error("unsupported frame_capture.provider: " + value);
}

auto ParseFrameCaptureInitMode(const std::string& value)
  -> oxygen::FrameCaptureInitMode
{
  if (value == "disabled") {
    return oxygen::FrameCaptureInitMode::kDisabled;
  }
  if (value == "attached") {
    return oxygen::FrameCaptureInitMode::kAttachedOnly;
  }
  if (value == "search") {
    return oxygen::FrameCaptureInitMode::kSearchPath;
  }
  if (value == "path") {
    return oxygen::FrameCaptureInitMode::kExplicitPath;
  }

  throw std::runtime_error("unsupported frame_capture.init_mode: " + value);
}

auto ParseFrameCaptureConfig(const nlohmann::json& json_config)
  -> oxygen::FrameCaptureConfig
{
  oxygen::FrameCaptureConfig config {};
  if (!json_config.contains("frame_capture")) {
    return config;
  }

  const auto& frame_capture = json_config.at("frame_capture");
  if (frame_capture.contains("provider")) {
    config.provider = ParseFrameCaptureProvider(
      frame_capture.at("provider").get<std::string>());
  }
  if (frame_capture.contains("init_mode")) {
    config.init_mode = ParseFrameCaptureInitMode(
      frame_capture.at("init_mode").get<std::string>());
  }
  if (frame_capture.contains("from_frame")) {
    config.from_frame = frame_capture.at("from_frame").get<uint64_t>();
  }
  if (frame_capture.contains("frame_count")) {
    config.frame_count = frame_capture.at("frame_count").get<uint32_t>();
  }
  if (frame_capture.contains("module_path")) {
    config.module_path = frame_capture.at("module_path").get<std::string>();
  }
  if (frame_capture.contains("capture_file_template")) {
    config.capture_file_template
      = frame_capture.at("capture_file_template").get<std::string>();
  }
  return config;
}

auto GetBackendInternal() -> std::shared_ptr<oxygen::graphics::d3d12::Graphics>&
{
  static std::shared_ptr<oxygen::graphics::d3d12::Graphics> graphics;
  return graphics;
}

auto CreateBackend(const oxygen::SerializedBackendConfig& config,
  const oxygen::SerializedPathFinderConfig& path_finder_config) -> void*
{
  auto& backend = GetBackendInternal();
  if (!backend) {
    try {
      auto instance = std::make_unique<oxygen::graphics::d3d12::Graphics>(
        config, path_finder_config);
      auto lifetime = instance->GetBackendLifetime();
      backend = std::static_pointer_cast<oxygen::graphics::d3d12::Graphics>(
        oxygen::graphics::AdoptBackendObject(
          std::move(instance), std::move(lifetime)));
    } catch (const std::exception& ex) {
      LOG_F(ERROR, "Failed to create D3D12 backend: {}", ex.what());
      backend.reset();
      return nullptr;
    } catch (...) {
      LOG_F(ERROR, "Failed to create D3D12 backend: unknown error");
      backend.reset();
      return nullptr;
    }
  }
  return backend.get();
}

auto DestroyBackend() -> void
{
  LOG_SCOPE_F(INFO, "DestroyBackend");
  auto& backend = GetBackendInternal();
  if (backend) {
    // Ensure async tasks are stopped and resources are released in a safe
    // order before resetting the backend instance.
    backend->Close();
  }
  backend.reset();
}

//! Visit `report` as a backend record; everything the record points to lives
//! for the duration of the call.
auto VisitReport(void* context,
  const oxygen::graphics::AdapterVisitorFunc visit,
  const oxygen::graphics::d3d12::AdapterReport& report) -> void
{
  namespace d3d12 = oxygen::graphics::d3d12;

  const auto missing = report.shortfalls
    | std::views::transform(
      [](const std::string& shortfall) { return shortfall.c_str(); })
    | std::ranges::to<std::vector>();
  auto record = oxygen::graphics::GraphicsAdapterRecord {
    .name = report.info.Name().c_str(),
    .vendor_id = report.info.VendorId(),
    .device_id = report.info.DeviceId(),
    .dedicated_memory = report.info.Memory(),
    .has_display = report.info.IsConnectedToDisplay(),
    .features = nullptr,
    .missing_requirements = missing.data(),
    .missing_requirement_count = missing.size(),
    .default_choice = report.info.IsBest(),
  };
  if (!report.features.has_value()) {
    visit(context, record);
    return;
  }

  const auto& features = *report.features;
  const auto feature_level
    = std::string { d3d12::FeatureLevelName(features.feature_level) };
  const auto shader_model = d3d12::ShaderModelName(features.shader_model);
  const auto ray_tracing = d3d12::RaytracingTierName(features.raytracing_tier);
  const auto sampler_feedback
    = d3d12::SamplerFeedbackTierName(features.sampler_feedback_tier);
  const auto feature_record = oxygen::graphics::GraphicsAdapterFeaturesRecord {
    .feature_level = feature_level.c_str(),
    .shader_model = shader_model.c_str(),
    .binding_tier = static_cast<std::uint32_t>(features.resource_binding_tier),
    .wave_ops = features.wave_ops,
    .memory_architecture = features.memory_architecture,
    .ray_tracing = ray_tracing.c_str(),
    .variable_shading_rate
    = static_cast<std::uint32_t>(features.variable_shading_rate_tier),
    .mesh_shaders = d3d12::MeshShaderTierNumber(features.mesh_shader_tier),
    .sampler_feedback = sampler_feedback.c_str(),
  };
  record.features = &feature_record;
  visit(context, record);
}

auto EnumerateAdapters(
  void* context, const oxygen::graphics::AdapterVisitorFunc visit) -> bool
{
  try {
    const auto reports = oxygen::graphics::d3d12::DeviceManager::ListAdapters(
      oxygen::graphics::d3d12::DeviceManagerDesc {
        .enable_debug_layer = false,
        .enable_aftermath = false,
      });
    for (const auto& report : reports) {
      VisitReport(context, visit, report);
    }
    return true;
  } catch (const std::exception& ex) {
    LOG_F(ERROR, "Failed to enumerate D3D12 adapters: {}", ex.what());
    return false;
  } catch (...) {
    LOG_F(ERROR, "Failed to enumerate D3D12 adapters: unknown error");
    return false;
  }
}

} // namespace

//===----------------------------------------------------------------------===//
// Public implementation of the graphics backend API.
//===----------------------------------------------------------------------===//

extern "C" __declspec(dllexport) auto GetGraphicsModuleApi() -> void*
{
  static oxygen::graphics::GraphicsModuleApi render_module;
  render_module.CreateBackend = CreateBackend;
  render_module.DestroyBackend = DestroyBackend;
  render_module.EnumerateAdapters = EnumerateAdapters;
  return &render_module;
}

//===----------------------------------------------------------------------===//
// DescriptorAllocator Component
//===----------------------------------------------------------------------===//

namespace {

constexpr auto ToD3d12Address(const oxygen::TextureAddress address) noexcept
  -> D3D12_TEXTURE_ADDRESS_MODE
{
  switch (address) {
  case oxygen::TextureAddress::kMirror:
    return D3D12_TEXTURE_ADDRESS_MODE_MIRROR;
  case oxygen::TextureAddress::kClamp:
    return D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
  case oxygen::TextureAddress::kRepeat:
    break;
  }
  return D3D12_TEXTURE_ADDRESS_MODE_WRAP;
}

constexpr auto ToD3d12Filter(const oxygen::TextureFilter filter) noexcept
  -> D3D12_FILTER_TYPE
{
  return filter == oxygen::TextureFilter::kLinear ? D3D12_FILTER_TYPE_LINEAR
                                                  : D3D12_FILTER_TYPE_POINT;
}

auto MakeTextureSamplerDesc(const oxygen::TextureSamplerState& state) noexcept
  -> D3D12_SAMPLER_DESC
{
  // D3D12 always has a mip filter, so `kNone` is the nearest one kept on the
  // first level. The limit is above 0 because a level clamped to 0 selects the
  // mag filter for minified pixels; below 0.5 the nearest level is still 0.
  constexpr auto kFirstLevelOnly = 0.25F;
  const auto no_mips = state.mip_filter == oxygen::TextureMipFilter::kNone;
  const auto mip_filter = state.mip_filter == oxygen::TextureMipFilter::kLinear
    ? D3D12_FILTER_TYPE_LINEAR
    : D3D12_FILTER_TYPE_POINT;
  return D3D12_SAMPLER_DESC {
    .Filter = D3D12_ENCODE_BASIC_FILTER(ToD3d12Filter(state.min_filter),
      ToD3d12Filter(state.mag_filter), mip_filter,
      D3D12_FILTER_REDUCTION_TYPE_STANDARD),
    .AddressU = ToD3d12Address(state.address_u),
    .AddressV = ToD3d12Address(state.address_v),
    .AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP,
    .MipLODBias = 0.0F,
    .MaxAnisotropy = 1,
    .ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER,
    .BorderColor = { 0.0F, 0.0F, 0.0F, 0.0F },
    .MinLOD = 0.0F,
    .MaxLOD = no_mips ? kFirstLevelOnly : D3D12_FLOAT32_MAX,
  };
}

class DescriptorAllocatorComponent : public oxygen::Component {
  OXYGEN_COMPONENT(DescriptorAllocatorComponent)
  OXYGEN_COMPONENT_REQUIRES(oxygen::graphics::d3d12::DeviceManager)

public:
  explicit DescriptorAllocatorComponent() = default;

  OXYGEN_MAKE_NON_COPYABLE(DescriptorAllocatorComponent)
  OXYGEN_DEFAULT_MOVABLE(DescriptorAllocatorComponent)

  ~DescriptorAllocatorComponent() override = default;

  [[nodiscard]] auto GetAllocator() const -> const auto& { return *allocator_; }
  [[nodiscard]] auto GetAllocator() -> auto& { return *allocator_; }
  [[nodiscard]] auto ShareAllocator() const -> const auto&
  {
    return allocator_;
  }

protected:
  auto UpdateDependencies(
    const std::function<Component&(oxygen::TypeId)>& get_component) noexcept
    -> void override
  {
    using oxygen::graphics::DescriptorVisibility;
    using oxygen::graphics::ResourceViewType;
    using oxygen::graphics::d3d12::D3D12HeapAllocationStrategy;
    using oxygen::graphics::d3d12::DescriptorAllocator;
    using oxygen::graphics::d3d12::DeviceManager;

    oxygen::graphics::d3d12::dx::IDevice* device {};
    try {
      // OXYGEN_COMPONENT_REQUIRES guarantees this dependency's exact type;
      // engine RTTI is disabled.
      const auto& dm = static_cast<DeviceManager&>(
        get_component(DeviceManager::ClassTypeId()));
      device = dm.Device();
      DCHECK_NOTNULL_F(device, "DeviceManager not properly initialized");
      allocator_ = std::make_shared<DescriptorAllocator>(
        std::make_shared<D3D12HeapAllocationStrategy>(device), device);

    } catch (...) {
      // Lookup/allocation failures cannot cross Component's noexcept hook.
      std::terminate();
    }

    // Ensure shader-visible heaps (CBV_SRV_UAV and SAMPLER) exist up-front.
    // Some pipelines expect directly-indexed sampler/srv heaps at pipeline
    // signature time. Create initial segments so command recording can bind
    // descriptor heaps even if no descriptors have been allocated yet.
    try {
      // Reserve will create initial segments when none exist according to
      // BaseDescriptorAllocator::Reserve.
      auto _ = allocator_->ReserveRaw(ResourceViewType::kStructuredBuffer_SRV,
        DescriptorVisibility::kShaderVisible, oxygen::bindless::Count { 1 });
      _ = allocator_->ReserveRaw(ResourceViewType::kSampler,
        DescriptorVisibility::kShaderVisible, oxygen::bindless::Count { 1 });

      // Create the static samplers of the bindless ABI (Bindless.yaml), in
      // slot order; shaders index them by their generated K_SAMPLER_* names.
      if (!default_sampler_.IsValid()) {
        default_sampler_ = allocator_->AllocateBindless(
          oxygen::bindless::generated::kSamplersDomain,
          ResourceViewType::kSampler);
        CHECK_F(!default_sampler_.IsValid()
            || allocator_->GetShaderVisibleIndex(default_sampler_)
              == oxygen::ShaderVisibleIndex { oxygen::bindless::generated::
                  kLinearWrapSamplerIndex },
          "Static sampler allocated out of its ABI slot");
        if (default_sampler_.IsValid()) {
          const auto sampler_desc = D3D12_SAMPLER_DESC {
            .Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR,
            .AddressU = D3D12_TEXTURE_ADDRESS_MODE_WRAP,
            .AddressV = D3D12_TEXTURE_ADDRESS_MODE_WRAP,
            .AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP,
            .MipLODBias = 0.0F,
            .MaxAnisotropy = 1,
            .ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER,
            .BorderColor = { 0.0F, 0.0F, 0.0F, 0.0F },
            .MinLOD = 0.0F,
            .MaxLOD = D3D12_FLOAT32_MAX,
          };

          device->CreateSampler(
            &sampler_desc, allocator_->GetCpuHandle(default_sampler_));
          DLOG_F(2, "Default sampler created at bindless index {}",
            default_sampler_.GetBindlessHandle().get());
        }
      }

      if (!shadow_comparison_sampler_.IsValid()) {
        shadow_comparison_sampler_ = allocator_->AllocateBindless(
          oxygen::bindless::generated::kSamplersDomain,
          ResourceViewType::kSampler);
        CHECK_F(!shadow_comparison_sampler_.IsValid()
            || allocator_->GetShaderVisibleIndex(shadow_comparison_sampler_)
              == oxygen::ShaderVisibleIndex { oxygen::bindless::generated::
                  kShadowComparisonSamplerIndex },
          "Static sampler allocated out of its ABI slot");
        if (shadow_comparison_sampler_.IsValid()) {
          const auto sampler_desc = D3D12_SAMPLER_DESC {
            .Filter = D3D12_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT,
            .AddressU = D3D12_TEXTURE_ADDRESS_MODE_BORDER,
            .AddressV = D3D12_TEXTURE_ADDRESS_MODE_BORDER,
            .AddressW = D3D12_TEXTURE_ADDRESS_MODE_BORDER,
            .MipLODBias = 0.0F,
            .MaxAnisotropy = 1,
            .ComparisonFunc = D3D12_COMPARISON_FUNC_GREATER_EQUAL,
            .BorderColor = { 0.0F, 0.0F, 0.0F, 0.0F },
            .MinLOD = 0.0F,
            .MaxLOD = D3D12_FLOAT32_MAX,
          };

          device->CreateSampler(&sampler_desc,
            allocator_->GetCpuHandle(shadow_comparison_sampler_));
          DLOG_F(2, "Shadow comparison sampler created at bindless index {}",
            shadow_comparison_sampler_.GetBindlessHandle().get());
        }
      }

      if (!point_clamp_sampler_.IsValid()) {
        point_clamp_sampler_ = allocator_->AllocateBindless(
          oxygen::bindless::generated::kSamplersDomain,
          ResourceViewType::kSampler);
        CHECK_F(!point_clamp_sampler_.IsValid()
            || allocator_->GetShaderVisibleIndex(point_clamp_sampler_)
              == oxygen::ShaderVisibleIndex { oxygen::bindless::generated::
                  kPointClampSamplerIndex },
          "Static sampler allocated out of its ABI slot");
        if (point_clamp_sampler_.IsValid()) {
          const auto sampler_desc = D3D12_SAMPLER_DESC {
            .Filter = D3D12_FILTER_MIN_MAG_MIP_POINT,
            .AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
            .AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
            .AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
            .MipLODBias = 0.0F,
            .MaxAnisotropy = 1,
            .ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER,
            .BorderColor = { 0.0F, 0.0F, 0.0F, 0.0F },
            .MinLOD = 0.0F,
            .MaxLOD = D3D12_FLOAT32_MAX,
          };

          device->CreateSampler(
            &sampler_desc, allocator_->GetCpuHandle(point_clamp_sampler_));
          DLOG_F(2, "Point clamp sampler created at bindless index {}",
            point_clamp_sampler_.GetBindlessHandle().get());
        }
      }

      if (!linear_clamp_sampler_.IsValid()) {
        linear_clamp_sampler_ = allocator_->AllocateBindless(
          oxygen::bindless::generated::kSamplersDomain,
          ResourceViewType::kSampler);
        CHECK_F(!linear_clamp_sampler_.IsValid()
            || allocator_->GetShaderVisibleIndex(linear_clamp_sampler_)
              == oxygen::ShaderVisibleIndex { oxygen::bindless::generated::
                  kLinearClampSamplerIndex },
          "Static sampler allocated out of its ABI slot");
        if (linear_clamp_sampler_.IsValid()) {
          // Mirrors UE5.7's TStaticSamplerState<SF_Bilinear> use for the sky
          // atmosphere LUT family. Clamp is critical here: transmittance and
          // camera-aerial LUTs are non-periodic, so wrap pulls energy from the
          // opposite edge and causes visible horizon artifacts.
          const auto sampler_desc = D3D12_SAMPLER_DESC {
            .Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR,
            .AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
            .AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
            .AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
            .MipLODBias = 0.0F,
            .MaxAnisotropy = 1,
            .ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER,
            .BorderColor = { 0.0F, 0.0F, 0.0F, 0.0F },
            .MinLOD = 0.0F,
            .MaxLOD = D3D12_FLOAT32_MAX,
          };

          device->CreateSampler(
            &sampler_desc, allocator_->GetCpuHandle(linear_clamp_sampler_));
          DLOG_F(2, "Linear clamp sampler created at bindless index {}",
            linear_clamp_sampler_.GetBindlessHandle().get());
        }
      }

      if (texture_samplers_.empty()) {
        texture_samplers_.reserve(oxygen::kTextureSamplerCount);
        for (std::uint32_t offset = 0U; offset < oxygen::kTextureSamplerCount;
          ++offset) {
          auto handle = allocator_->AllocateBindless(
            oxygen::bindless::generated::kSamplersDomain,
            ResourceViewType::kSampler);
          CHECK_F(handle.IsValid()
              && allocator_->GetShaderVisibleIndex(handle)
                == oxygen::ShaderVisibleIndex { oxygen::bindless::generated::
                                                  kTextureSamplerTableIndex
                  + offset },
            "Texture sampler allocated out of its ABI slot");
          const auto sampler_desc
            = MakeTextureSamplerDesc(oxygen::TextureSamplerStateAt(offset));
          device->CreateSampler(
            &sampler_desc, allocator_->GetCpuHandle(handle));
          texture_samplers_.push_back(std::move(handle));
        }
      }
    } catch (const std::exception& ex) {
      LOG_F(WARNING, "Failed to eagerly create shader-visible heaps: {}",
        ex.what());
    }
  }

private:
  std::shared_ptr<oxygen::graphics::d3d12::DescriptorAllocator> allocator_;
  oxygen::graphics::DescriptorAllocationHandle default_sampler_;
  oxygen::graphics::DescriptorAllocationHandle shadow_comparison_sampler_;
  oxygen::graphics::DescriptorAllocationHandle point_clamp_sampler_;
  oxygen::graphics::DescriptorAllocationHandle linear_clamp_sampler_;
  std::vector<oxygen::graphics::DescriptorAllocationHandle> texture_samplers_;
};

} // namespace

//===----------------------------------------------------------------------===//
// The Graphics class methods
//===----------------------------------------------------------------------===//

using oxygen::graphics::ComputePipelineDesc;
using oxygen::graphics::GraphicsPipelineDesc;
using oxygen::graphics::d3d12::Graphics;

auto Graphics::GetFactory() const -> dx::IFactory*
{
  auto* factory = GetComponent<DeviceManager>().Factory();
  CHECK_NOTNULL_F(factory, "graphics backend not properly initialized");
  return factory;
}

auto Graphics::GetDescriptorAllocator() const
  -> const graphics::DescriptorAllocator&
{
  return GetComponent<DescriptorAllocatorComponent>().GetAllocator();
}

auto Graphics::GetDescriptorAllocator() -> graphics::DescriptorAllocator&
{
  return GetComponent<DescriptorAllocatorComponent>().GetAllocator();
}

auto Graphics::GetTimestampQueryProvider() const
  -> observer_ptr<graphics::TimestampQueryProvider>
{
  return observer_ptr<graphics::TimestampQueryProvider>(
    timestamp_query_backend_.get());
}

auto Graphics::GetReadbackManager() const
  -> observer_ptr<graphics::ReadbackManager>
{
  return observer_ptr<graphics::ReadbackManager>(readback_manager_.get());
}

auto Graphics::GetFrameCaptureController() const
  -> observer_ptr<graphics::FrameCaptureController>
{
  return observer_ptr<graphics::FrameCaptureController>(
    frame_capture_controller_.get());
}

auto Graphics::CreateImGuiGraphicsBackend() const
  -> std::unique_ptr<graphics::imgui::ImGuiGraphicsBackend>
{
  return std::make_unique<D3D12ImGuiGraphicsBackend>();
}

auto Graphics::GetCurrentDevice() const -> dx::IDevice*
{
  auto* device = GetComponent<DeviceManager>().Device();
  CHECK_NOTNULL_F(device, "graphics backend not properly initialized");
  return device;
}

auto Graphics::GetAllocator() const -> D3D12MA::Allocator*
{
  auto* allocator = GetComponent<DeviceManager>().Allocator();
  CHECK_NOTNULL_F(allocator, "graphics backend not properly initialized");
  return allocator;
}

Graphics::Graphics()
  : Base("Dummy Graphics Backend")
{
}

Graphics::~Graphics() { Close(); }

Graphics::Graphics(const SerializedBackendConfig& config,
  const SerializedPathFinderConfig& path_finder_config)
  : Base("D3D12 Backend")
{
  LOG_SCOPE_FUNCTION(INFO);

  // Parse JSON configuration
  nlohmann::json jsonConfig
    = nlohmann::json::parse(std::string_view(config.json_data, config.size));

  oxygen::PathFinderConfig parsed_path_finder_config {};
  if (path_finder_config.json_data != nullptr && path_finder_config.size > 0U) {
    const auto path_finder_json = nlohmann::json::parse(
      std::string_view(path_finder_config.json_data, path_finder_config.size));
    std::filesystem::path workspace_root;
    std::filesystem::path shader_library;
    std::filesystem::path cvars_archive;

    if (path_finder_json.contains("workspace_root_path")) {
      workspace_root
        = path_finder_json.at("workspace_root_path").get<std::string>();
    }
    if (path_finder_json.contains("shader_library_path")) {
      shader_library
        = path_finder_json.at("shader_library_path").get<std::string>();
    }

    if (!workspace_root.empty() || !shader_library.empty()
      || !cvars_archive.empty()) {
      auto builder = oxygen::PathFinderConfig::Create();
      if (!workspace_root.empty()) {
        builder
          = std::move(builder).WithWorkspaceRoot(std::move(workspace_root));
      }
      if (!shader_library.empty()) {
        builder
          = std::move(builder).WithShaderLibraryPath(std::move(shader_library));
      }
      parsed_path_finder_config = std::move(builder).Build();
    }
  }

  DeviceManagerDesc desc {};
  const auto frame_capture_config = ParseFrameCaptureConfig(jsonConfig);
  if (jsonConfig.contains("enable_debug_layer")) {
    desc.enable_debug_layer = jsonConfig.at("enable_debug_layer").get<bool>();
  }
  if (jsonConfig.contains("enable_validation")) {
    desc.enable_validation = jsonConfig.at("enable_validation").get<bool>();
  }
  if (jsonConfig.contains("enable_aftermath")) {
    desc.enable_aftermath = jsonConfig.at("enable_aftermath").get<bool>();
  }
  if (jsonConfig.contains("enable_dred")) {
    desc.enable_dred = jsonConfig.at("enable_dred").get<bool>();
  }
  if (!oxygen::AreGraphicsToolingOptionsMutuallyExclusive(
        desc.enable_debug_layer, desc.enable_aftermath)) {
    LOG_F(ERROR,
      "D3D12 Graphics rejected serialized tooling config: debug_layer={} "
      "aftermath={} (mutually exclusive)",
      desc.enable_debug_layer, desc.enable_aftermath);
    throw std::invalid_argument(
      "Serialized backend config cannot enable both the D3D12 debug layer "
      "and Nsight Aftermath");
  }
  LOG_F(INFO,
    "D3D12 Graphics resolved tooling config: debug_layer={} validation={} "
    "aftermath={} capture_provider={}",
    desc.enable_debug_layer, desc.enable_validation, desc.enable_aftermath,
    static_cast<int>(frame_capture_config.provider));
  desc.frame_capture = frame_capture_config;
  if (jsonConfig.contains("preferred_card_name")) {
    desc.preferred_card_name
      = jsonConfig.at("preferred_card_name").get<std::string>();
  }
  if (jsonConfig.contains("preferred_card_device_id")) {
    desc.preferred_card_device_id
      = jsonConfig.at("preferred_card_device_id").get<oxygen::DeviceId>();
  }
  if (jsonConfig.contains("require_display")) {
    desc.require_display = jsonConfig.at("require_display").get<bool>();
  }
  if (jsonConfig.contains("enable_vsync")) {
    enable_vsync_ = jsonConfig.at("enable_vsync").get<bool>();
  }
  AddComponent<DeviceManager>(desc);
  capabilities_ = graphics::GraphicsCapabilities {
    .memory_architecture
    = GetComponent<DeviceManager>().Features().memory_architecture,
  };
  CreateIndirectCommandSignatures();
  if (frame_capture_config.provider
    == oxygen::FrameCaptureProvider::kRenderDoc) {
    frame_capture_controller_
      = CreateRenderDocFrameCaptureController(*this, frame_capture_config);
  } else if (frame_capture_config.provider
    == oxygen::FrameCaptureProvider::kPix) {
    frame_capture_controller_
      = CreatePixFrameCaptureController(frame_capture_config);
  }
  AddComponent<EngineShaders>(std::move(parsed_path_finder_config));
  AddComponent<DescriptorAllocatorComponent>();
  auto native = std::make_unique<NativeLifetime>();
  native->debug_layer = GetComponent<DeviceManager>().ShareDebugLayer();
  native->device = GetCurrentDevice();
  native->memory_allocator = GetAllocator();
  native->descriptors
    = GetComponent<DescriptorAllocatorComponent>().ShareAllocator();
  native_lifetime_
    = std::static_pointer_cast<NativeLifetime>(AdoptBackendObject(
      native.release(),
      [](void* object) noexcept -> void {
        const auto owner = std::unique_ptr<NativeLifetime>(
          static_cast<NativeLifetime*>(object));
      },
      GetBackendLifetime()));
  SetNativeLifetimeToken(native_lifetime_);
  AddComponent<detail::PipelineStateCache>(this);
  timestamp_query_backend_ = std::make_unique<TimestampQueryBackend>(*this);
  readback_manager_ = std::make_unique<D3D12ReadbackManager>(*this);
}

auto Graphics::SetVSyncEnabled(const bool enabled) -> void
{
  if (enable_vsync_ == enabled) {
    return;
  }
  enable_vsync_ = enabled;
  LOG_F(INFO, "D3D12 Graphics: enable_vsync={}", enable_vsync_);
}

auto Graphics::CreateCommandQueue(const QueueKey& queue_key, QueueRole role)
  -> std::shared_ptr<graphics::CommandQueue>
{
  return std::make_shared<CommandQueue>(queue_key.get(), role, this);
}

auto Graphics::CreateCommandListImpl(QueueRole role,
  std::string_view command_list_name) -> std::unique_ptr<graphics::CommandList>
{
  return std::make_unique<CommandList>(command_list_name, role, this);
}

auto Graphics::CreateCommandRecorder(
  std::shared_ptr<graphics::CommandList> command_list,
  observer_ptr<graphics::CommandQueue> target_queue)
  -> std::unique_ptr<graphics::CommandRecorder>
{
  auto this_shared = RetainBackendOwner();
  auto d3d12_graphics = std::static_pointer_cast<Graphics>(this_shared);
  return std::make_unique<CommandRecorder>(
    d3d12_graphics, std::move(command_list), target_queue);
}

auto Graphics::GetFormatPlaneCount(DXGI_FORMAT format) const -> uint8_t
{
  uint8_t& plane_count = dxgi_format_plane_count_cache_[format];
  constexpr auto kUnsupportedPlaneCount = std::numeric_limits<uint8_t>::max();
  if (plane_count == 0) {
    D3D12_FEATURE_DATA_FORMAT_INFO format_info
      = { .Format = format, .PlaneCount = 1 };
    if (FAILED(GetCurrentDevice()->CheckFeatureSupport(
          D3D12_FEATURE_FORMAT_INFO, &format_info, sizeof(format_info)))) {
      // Format is not supported - store a special value in the cache to avoid
      // querying later
      plane_count = kUnsupportedPlaneCount;
    } else {
      // Format supported - store the plane count in the cache
      plane_count = format_info.PlaneCount;
    }
  }

  if (plane_count == kUnsupportedPlaneCount) {
    return 0;
  }

  return plane_count;
}

auto Graphics::CreateIndirectCommandSignatures() -> void
{
  using Kind = graphics::CommandRecorder::IndirectCommandKind;
  const auto create
    = [this](const Kind kind, const D3D12_INDIRECT_ARGUMENT_TYPE type,
        const UINT byte_stride) -> void {
    // Draw and dispatch arguments carry no extra parameters in the union.
    auto argument = D3D12_INDIRECT_ARGUMENT_DESC {};
    argument.Type = type;
    const auto desc = D3D12_COMMAND_SIGNATURE_DESC {
      .ByteStride = byte_stride,
      .NumArgumentDescs = 1U,
      .pArgumentDescs = &argument,
      .NodeMask = 0U,
    };
    // No argument changes root arguments, so the signature takes no root
    // signature and works with every pipeline.
    auto& signature
      = indirect_command_signatures_.at(static_cast<std::size_t>(kind));
    oxygen::windows::ThrowOnFailed(GetCurrentDevice()->CreateCommandSignature(
                                     &desc, nullptr, IID_PPV_ARGS(&signature)),
      "Failed to create indirect command signature");
  };
  create(Kind::kDraw, D3D12_INDIRECT_ARGUMENT_TYPE_DRAW,
    sizeof(D3D12_DRAW_ARGUMENTS));
  create(Kind::kDispatch, D3D12_INDIRECT_ARGUMENT_TYPE_DISPATCH,
    sizeof(D3D12_DISPATCH_ARGUMENTS));
}

auto Graphics::GetIndirectCommandSignature(
  const graphics::CommandRecorder::IndirectCommandKind kind) const
  -> ID3D12CommandSignature*
{
  return indirect_command_signatures_.at(static_cast<std::size_t>(kind)).Get();
}

auto Graphics::CreateSurface(std::weak_ptr<platform::Window> window_weak,
  const observer_ptr<graphics::CommandQueue> command_queue) const
  -> std::unique_ptr<Surface>
{
  const auto admission = GetBackendLifetime()->AcquireOperation();
  DCHECK_F(!window_weak.expired());
  DCHECK_NOTNULL_F(command_queue);

  const auto* queue = static_cast<CommandQueue*>(command_queue.get());
  auto surface = std::make_unique<detail::WindowSurface>(
    window_weak, queue->GetCommandQueue(), this);
  if (!surface->GetComponent<detail::SwapChain>().IsValid()) {
    throw std::runtime_error(
      "Failed to create D3D12 window surface swap chain");
  }
  // Implicit upcast: unique_ptr<WindowSurface> → unique_ptr<Surface>
  return { std::move(surface) };
}

auto Graphics::CreateSurfaceFromNative(void* /*native_handle*/,
  const observer_ptr<graphics::CommandQueue> command_queue)
  -> std::shared_ptr<Surface>
{
  const auto admission = GetBackendLifetime()->AcquireOperation();
  // native_handle is unused for CompositionSurface as we create the SwapChain
  // internally and expose it via GetSwapChain() for the interop layer to
  // connect.
  DCHECK_NOTNULL_F(command_queue);

  const auto* queue = static_cast<CommandQueue*>(command_queue.get());
  const auto surface = std::make_shared<detail::CompositionSurface>(
    queue->GetCommandQueue(), this);
  if (!surface->GetComponent<detail::CompositionSwapChain>().IsValid()) {
    throw std::runtime_error(
      "Failed to create D3D12 composition surface swap chain");
  }
  CHECK_NOTNULL_F(surface, "Failed to create composition surface");
  return std::static_pointer_cast<Surface>(surface);
}

auto Graphics::GetShader(const ShaderRequest& request) const
  -> std::shared_ptr<IShaderByteCode>
{
  return GetComponent<EngineShaders>().GetShader(request);
}

auto Graphics::GetMemoryStatistics() const -> MemoryStatistics
{
  auto* allocator = GetAllocator();
  CHECK_NOTNULL_F(allocator);
  auto local = D3D12MA::Budget {};
  auto non_local = D3D12MA::Budget {};
  allocator->GetBudget(&local, &non_local);
  const auto convert
    = [](const D3D12MA::Budget& budget) -> MemorySegmentStatistics {
    return {
      .allocation_count = budget.Stats.AllocationCount,
      .block_count = budget.Stats.BlockCount,
      .allocation_bytes = SizeBytes { budget.Stats.AllocationBytes },
      .block_bytes = SizeBytes { budget.Stats.BlockBytes },
      .estimated_usage_bytes = SizeBytes { budget.UsageBytes },
      .estimated_budget_bytes = SizeBytes { budget.BudgetBytes },
    };
  };
  return { .local = convert(local), .non_local = convert(non_local) };
}

namespace {

auto DescribeSegment(
  const oxygen::graphics::d3d12::MemorySegmentStatistics& segment)
  -> std::string
{
  constexpr auto kBytesPerMebibyte = 1024.0 * 1024.0;
  return fmt::format("{} resources take {:.1f} MB of {:.1f} MB in {} blocks",
    segment.allocation_count,
    static_cast<double>(segment.allocation_bytes.get()) / kBytesPerMebibyte,
    static_cast<double>(segment.block_bytes.get()) / kBytesPerMebibyte,
    segment.block_count);
}

auto ToJson(const oxygen::graphics::d3d12::MemorySegmentStatistics& segment)
  -> nlohmann::json
{
  return {
    { "resources", segment.allocation_count },
    { "resource_bytes", segment.allocation_bytes.get() },
    { "blocks", segment.block_count },
    { "block_bytes", segment.block_bytes.get() },
    { "process_bytes", segment.estimated_usage_bytes.get() },
    { "budget_bytes", segment.estimated_budget_bytes.get() },
  };
}

} // namespace

auto Graphics::RegisterCommands(
  const observer_ptr<commands::CommandRegistry> registry) noexcept -> void
{
  Base::RegisterCommands(registry);
  if (registry == nullptr) {
    return;
  }
  static_cast<void>(registry->Register(commands::CommandDefinition {
    .name = "gfx.memory.stats",
    .label = "Memory Statistics",
    .help
    = "Tell how much memory resources take, and how much is kept for them",
    .flags = commands::CommandFlags::kDevOnly,
    .handler = [this](const commands::CommandArgs&,
                 const commands::CommandContext&) -> commands::CommandResult {
      const auto stats = GetMemoryStatistics();
      auto output = fmt::format("video memory: {}\nsystem memory: {}",
        DescribeSegment(stats.local), DescribeSegment(stats.non_local));
      LOG_F(INFO, "{}", output);
      return commands::CommandResult::Success(std::move(output),
        {
          { "video", ToJson(stats.local) },
          { "system", ToJson(stats.non_local) },
        });
    },
  }));
}

auto Graphics::AllocateResource(const AllocationBudgetTag& tag,
  const D3D12MA::ALLOCATION_DESC& requested_allocation,
  const D3D12_RESOURCE_DESC& description, D3D12_RESOURCE_STATES initial_state,
  const D3D12_CLEAR_VALUE* clear_value, D3D12MA::Allocation** allocation,
  ID3D12Resource** resource) const -> AllocationReservation
{
  const auto lock = std::scoped_lock(resource_allocation_mutex_);
  *allocation = nullptr;
  *resource = nullptr;
  const auto requirements
    = GetCurrentDevice()->GetResourceAllocationInfo(0U, 1U, &description);
  if (requirements.SizeInBytes == std::numeric_limits<std::uint64_t>::max()
    || requirements.SizeInBytes == 0U) {
    throw std::invalid_argument(
      "Invalid native resource allocation requirements");
  }
  const auto requested = SizeBytes { requirements.SizeInBytes };
  auto charge = AllocationReservation {};
  if (tag.owner) {
    charge = tag.owner->Reserve(requested, tag.category);
  }
  // The driver's budget for the segment the allocation lands in: on a UMA
  // adapter every heap type shares the local segment.
  struct SegmentRoom {
    std::string_view name;
    D3D12MA::Budget budget;
    std::uint64_t remaining;
    std::uint64_t headroom;
    std::uint64_t available;
  };
  const auto segment_room = [&] -> SegmentRoom {
    auto local = D3D12MA::Budget {};
    auto non_local = D3D12MA::Budget {};
    GetAllocator()->GetBudget(&local, &non_local);
    const auto uma = GetAllocator()->IsUMA() != FALSE;
    const auto is_local
      = uma || requested_allocation.HeapType == D3D12_HEAP_TYPE_DEFAULT;
    const auto& segment = is_local ? local : non_local;
    const auto committed
      = std::max(segment.UsageBytes, segment.Stats.BlockBytes);
    const auto headroom = tag.owner->Snapshot().limits.driver_headroom.get();
    const auto remaining
      = committed < segment.BudgetBytes ? segment.BudgetBytes - committed : 0U;
    auto name = std::string_view { "unified" };
    if (!uma) {
      name = is_local ? "local" : "non-local";
    }
    return {
      .name = name,
      .budget = segment,
      .remaining = remaining,
      .headroom = headroom,
      .available = headroom < remaining ? remaining - headroom : 0U,
    };
  };
  const auto reject = [&](const SegmentRoom& room) -> void {
    tag.owner->RecordRejection(requested, SizeBytes { room.available });
    LOG_F(WARNING,
      "Allocation of {} bytes refused by the {} segment: budget {}, usage {}, "
      "heap blocks {}, driver headroom {}",
      requested.get(), room.name, room.budget.BudgetBytes,
      room.budget.UsageBytes, room.budget.Stats.BlockBytes, room.headroom);
    throw AllocationBudgetExceeded { requested, SizeBytes { room.available },
      SizeBytes { room.headroom } };
  };
  const auto check_parent = [&](const std::uint64_t growth) -> void {
    if (!tag.owner) {
      return;
    }
    if (const auto room = segment_room();
      growth > room.available || room.headroom > room.remaining) {
      reject(room);
    }
  };
  auto request = requested_allocation;
  if (tag.owner) {
    // Scoped admission must not turn the driver's residency budget into a
    // hard allocation limit for unrelated material textures or buffers.
    request.Flags = static_cast<D3D12MA::ALLOCATION_FLAGS>(
      static_cast<unsigned>(request.Flags)
      | static_cast<unsigned>(D3D12MA::ALLOCATION_FLAG_WITHIN_BUDGET));
  }
  HRESULT result = E_OUTOFMEMORY;
  if (tag.owner
    && (static_cast<unsigned>(request.Flags)
         & static_cast<unsigned>(D3D12MA::ALLOCATION_FLAG_COMMITTED))
      == 0U) {
    // Reuse existing heap space first. If no block can satisfy the request,
    // committed fallback has an exact incremental parent cost; it cannot
    // create an uncharged default-sized heap behind the headroom check.
    check_parent(0U);
    auto reuse = request;
    reuse.Flags = static_cast<D3D12MA::ALLOCATION_FLAGS>(
      static_cast<unsigned>(reuse.Flags)
      | static_cast<unsigned>(D3D12MA::ALLOCATION_FLAG_NEVER_ALLOCATE));
    result = GetAllocator()->CreateResource(&reuse, &description, initial_state,
      clear_value, allocation, IID_PPV_ARGS(resource));
    if (FAILED(result)) {
      request.Flags = static_cast<D3D12MA::ALLOCATION_FLAGS>(
        static_cast<unsigned>(request.Flags)
        | static_cast<unsigned>(D3D12MA::ALLOCATION_FLAG_COMMITTED));
    }
  }
  if (FAILED(result)) {
    check_parent(requirements.SizeInBytes);
    result = GetAllocator()->CreateResource(&request, &description,
      initial_state, clear_value, allocation, IID_PPV_ARGS(resource));
  }
  if (tag.owner && result == E_OUTOFMEMORY) {
    // Within-budget allocation refuses what the driver's segment budget
    // cannot hold: a budget decision, not an exhausted device. Any other
    // out-of-memory failure stays a COM error.
    if (const auto room = segment_room(); requested.get() > room.available) {
      reject(room);
    }
  }
  oxygen::windows::ThrowOnFailed(result);
  if (tag.owner) {
    charge.ReduceTo(SizeBytes { (*allocation)->GetSize() });
  }
  return charge;
}

auto Graphics::CreateTexture(const TextureDesc& desc) const
  -> std::shared_ptr<graphics::Texture>
{
  const auto admission = GetBackendLifetime()->AcquireOperation();
  return AdoptBackendObject(
    std::make_unique<Texture>(desc, this), GetNativeLifetimeToken());
}

auto Graphics::CreateTextureFromNativeObject(const TextureDesc& desc,
  const NativeResource& native) const -> std::shared_ptr<graphics::Texture>
{
  const auto admission = GetBackendLifetime()->AcquireOperation();
  return AdoptBackendObject(
    std::make_unique<Texture>(desc, native, this), GetNativeLifetimeToken());
}

auto Graphics::CreateBuffer(const BufferDesc& desc) const
  -> std::shared_ptr<graphics::Buffer>
{
  const auto admission = GetBackendLifetime()->AcquireOperation();
  return AdoptBackendObject(
    std::make_unique<Buffer>(desc, this), GetNativeLifetimeToken());
}

auto Graphics::GetOrCreateGraphicsPipeline(GraphicsPipelineDesc desc,
  const size_t hash) -> detail::PipelineStateCache::Entry
{
  auto& cache = GetComponent<detail::PipelineStateCache>();
  return cache.GetOrCreatePipeline<GraphicsPipelineDesc>(std::move(desc), hash);
}

auto Graphics::GetOrCreateComputePipeline(ComputePipelineDesc desc,
  const size_t hash) -> detail::PipelineStateCache::Entry
{
  auto& cache = GetComponent<detail::PipelineStateCache>();
  return cache.GetOrCreatePipeline<ComputePipelineDesc>(std::move(desc), hash);
}
