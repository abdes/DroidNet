//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <system_error>
#include <unordered_set>
#include <utility>
#include <vector>

#include <fmt/format.h>
#include <nlohmann/json.hpp>

#include <Oxygen/Base/Hash.h>
#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/ScopeGuard.h>
#include <Oxygen/Base/Sha256.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Commands/Params.h>
#include <Oxygen/Composition/TypeErased.h>
#include <Oxygen/Console/CVar.h>
#include <Oxygen/Console/Console.h>
#include <Oxygen/Core/AnyCache.h>
#include <Oxygen/Core/EngineTag.h>
#include <Oxygen/Core/Meta/Scripting/ScriptCompileMode.h>
#include <Oxygen/Data/PakFormat_scripting.h>
#include <Oxygen/Data/Schema/Generated.Units.h>
#include <Oxygen/Engine/Scripting/IScriptCompiler.h>
#include <Oxygen/Engine/Scripting/ScriptBytecodeBlob.h>
#include <Oxygen/Engine/Scripting/ScriptCompilationService.h>
#include <Oxygen/Engine/Scripting/ScriptSourceBlob.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Nursery.h>
#include <Oxygen/OxCo/Shared.h>
#include <Oxygen/OxCo/ThreadPool.h>
#include <Oxygen/Scripting/Analysis/ScriptDiagnostic.h>
#include <Oxygen/Serio/AtomicFile.h>
#include <Oxygen/Serio/Device.h>
#include <Oxygen/Serio/NativeFile.h>
#include <Oxygen/Serio/Record.h>
#include <Oxygen/Serio/RegionStream.h>
#include <Oxygen/Serio/Types.h>
#include <Oxygen/Serio/Writer.h>

namespace oxygen::scripting {
namespace {
  //! A diagnostic about compiling `source` that has no source location.
  auto ServiceDiagnostic(const DiagnosticCode code, std::string message,
    const ScriptSourceBlob& source) -> ScriptDiagnostic
  {
    return ScriptDiagnostic {
      .severity = DiagnosticSeverity::kError,
      .code = code,
      .message = std::move(message),
      .labels = {},
      .notes = { fmt::format("source: {}", source.GetCanonicalName().get()) },
      .help = std::nullopt,
      .slot = std::nullopt,
    };
  }

  auto MakeNoCompilerResult(const ScriptSourceBlob& source)
    -> IScriptCompilationService::Result
  {
    LOG_F(ERROR, "no compiler registered for language={}", source.Language());
    return {
      .success = false,
      .bytecode = nullptr,
      .diagnostics = { ServiceDiagnostic(DiagnosticCode::kNoCompiler,
        fmt::format("no compiler is registered for {} scripts",
          data::pak::scripting::to_string(source.Language())),
        source), },
    };
  }

  constexpr std::array<char, 8> kPersistentCacheMagic {
    'O',
    'X',
    'S',
    'C',
    'R',
    'P',
    'T',
    '\0',
  };
  constexpr uint32_t kPersistentCacheVersion = 3;
  constexpr size_t kPersistentCacheHeaderSize = 32U;
  constexpr size_t kPersistentCacheEntrySize = 76U;

#pragma pack(push, 1)
  struct PersistentCacheHeader final {
    std::array<char, 8> magic {};
    uint32_t version { 0 };
    uint32_t reserved { 0 };
    uint64_t index_offset { 0 };
    uint32_t entry_count { 0 };
    uint32_t reserved2 { 0 };
  };

  struct PersistentCacheEntry final {
    uint64_t key { 0 };
    uint64_t data_offset { 0 };
    uint32_t data_size { 0 };
    uint32_t language { 0 };
    uint32_t compression { 0 };
    uint32_t origin { 0 };
    uint32_t reserved { 0 };
    base::Sha256Digest content_hash {};
    uint64_t payload_checksum { 0 };
  };
#pragma pack(pop)
  static_assert(sizeof(PersistentCacheHeader) == kPersistentCacheHeaderSize);
  static_assert(sizeof(PersistentCacheEntry) == kPersistentCacheEntrySize);
} // namespace
} // namespace oxygen::scripting

// clang-format off
namespace oxygen::serio {
template <> inline constexpr bool kIsRecord<scripting::PersistentCacheHeader> = true;
template <> inline constexpr bool kIsRecord<scripting::PersistentCacheEntry> = true;
} // namespace oxygen::serio
// clang-format on

namespace oxygen::scripting {
namespace {

  auto MakePersistentBytecodeBlob(std::vector<uint8_t> payload,
    const uint32_t language, const uint32_t compression,
    const base::Sha256Digest& content_hash, const uint32_t origin)
    -> std::shared_ptr<const ScriptBytecodeBlob>
  {
    return std::make_shared<const ScriptBytecodeBlob>(
      ScriptBytecodeBlob::FromOwned(std::move(payload),
        static_cast<data::pak::scripting::ScriptLanguage>(language),
        static_cast<data::pak::scripting::ScriptCompression>(compression),
        content_hash, static_cast<ScriptBlobOrigin>(origin),
        ScriptBlobCanonicalName { "persistent-cache" }));
  }

  auto PayloadChecksum(
    const uint64_t key, const std::span<const uint8_t> payload) -> uint64_t
  {
    const auto words
      = std::array { key, ComputeFNV1a64(payload.data(), payload.size()) };
    return ComputeFNV1a64(words.data(), sizeof(words));
  }

  constexpr size_t kBytesPerMebibyte = size_t { 1024 } * 1024;

  //! Reads one record at `offset`; false on a short read or a device error.
  template <serio::Record T>
  auto ReadRecordAt(
    const serio::NativeFile& file, const uint64_t offset, T& record) -> bool
  {
    return serio::ReadExactlyAt(file, serio::ByteOffset { offset },
      std::as_writable_bytes(std::span<T, 1> { &record, 1 }))
      .has_value();
  }

  //! Reads and validates the cache file's header and index; nothing when any
  //! rule is violated.
  auto ReadPersistentIndex(const serio::NativeFile& file)
    -> std::optional<std::vector<PersistentCacheEntry>>
  {
    PersistentCacheHeader header {};
    if (!ReadRecordAt(file, 0, header) || header.magic != kPersistentCacheMagic
      || header.version != kPersistentCacheVersion) {
      return std::nullopt;
    }
    const auto size = file.Size();
    if (!size) {
      return std::nullopt;
    }
    const auto file_size = size->get();
    const auto index_size = static_cast<uint64_t>(header.entry_count)
      * sizeof(PersistentCacheEntry);
    if (header.reserved != 0 || header.reserved2 != 0
      || header.index_offset < sizeof(PersistentCacheHeader)
      || header.index_offset > file_size
      || index_size != file_size - header.index_offset) {
      return std::nullopt;
    }

    auto entries = std::vector<PersistentCacheEntry> {};
    entries.reserve(header.entry_count);
    auto keys = std::unordered_set<uint64_t> {};
    auto expected_payload_offset = uint64_t { sizeof(PersistentCacheHeader) };
    for (uint32_t i = 0; i < header.entry_count; ++i) {
      PersistentCacheEntry entry {};
      if (!ReadRecordAt(file,
            header.index_offset
              + (static_cast<uint64_t>(i) * sizeof(PersistentCacheEntry)),
            entry)) {
        return std::nullopt;
      }
      if (entry.data_offset != expected_payload_offset
        || entry.data_offset > header.index_offset || entry.data_size == 0
        || entry.data_size > header.index_offset - entry.data_offset
        || entry.language
          != static_cast<uint32_t>(data::pak::scripting::ScriptLanguage::kLuau)
        || entry.compression > static_cast<uint32_t>(
             data::pak::scripting::ScriptCompression::kZstd)
        || entry.origin > static_cast<uint32_t>(ScriptBlobOrigin::kExternalFile)
        || entry.reserved != 0 || !keys.insert(entry.key).second) {
        return std::nullopt;
      }
      entries.push_back(entry);
      expected_payload_offset += entry.data_size;
    }
    if (expected_payload_offset != header.index_offset) {
      return std::nullopt;
    }
    return entries;
  }

  //! Reads and validates a payload; nothing on a short read or when the
  //! key-bound checksum does not match (a replaced file's shifted offsets).
  auto ReadPayload(const serio::NativeFile& file, const uint64_t key,
    const auto& entry) -> std::optional<std::vector<uint8_t>>
  {
    auto payload = std::vector<uint8_t>(entry.data_size);
    if (!serio::ReadExactlyAt(file, serio::ByteOffset { entry.data_offset },
          std::as_writable_bytes(std::span(payload)))) {
      return std::nullopt;
    }
    if (PayloadChecksum(key, payload) != entry.payload_checksum) {
      return std::nullopt;
    }
    return payload;
  }

  //! Writes the placeholder header, the payloads and the index, then patches
  //! the header. Fills `index_entries`; false (logged) on any failure.
  auto WritePersistentCache(serio::RegionWriteStream<serio::NativeFile>& stream,
    const auto& sorted_snapshot,
    std::vector<PersistentCacheEntry>& index_entries) -> bool
  {
    auto header = PersistentCacheHeader {};
    header.magic = kPersistentCacheMagic;
    header.version = kPersistentCacheVersion;
    auto writer = serio::Writer(stream);
    if (!writer.Write(header)) {
      LOG_F(WARNING, "failed to write persistent cache snapshot");
      return false;
    }

    index_entries.reserve(sorted_snapshot.size());
    for (const auto& [key, payload] : sorted_snapshot) {
      if (payload == nullptr || payload->IsEmpty()) {
        continue;
      }
      const auto payload_bytes = payload->BytesView();
      if (payload_bytes.size() > std::numeric_limits<uint32_t>::max()) {
        LOG_F(WARNING, "persistent cache payload is too large (key={})", key);
        return false;
      }
      const auto data_offset = stream.Position().get();
      if (!stream.Write(std::as_bytes(payload_bytes))) {
        LOG_F(WARNING, "failed to write persistent cache snapshot");
        return false;
      }
      index_entries.push_back(PersistentCacheEntry {
        .key = key.get(),
        .data_offset = data_offset,
        .data_size = static_cast<uint32_t>(payload_bytes.size()),
        .language = static_cast<uint32_t>(payload->Language()),
        .compression = static_cast<uint32_t>(payload->Compression()),
        .origin = static_cast<uint32_t>(payload->GetOrigin()),
        .reserved = 0U,
        .content_hash = payload->ContentHash(),
        .payload_checksum = PayloadChecksum(key.get(), payload_bytes),
      });
    }

    header.index_offset = stream.Position().get();
    header.entry_count = static_cast<uint32_t>(index_entries.size());
    for (const auto& entry : index_entries) {
      if (!writer.Write(entry)) {
        LOG_F(WARNING, "failed to write persistent cache snapshot");
        return false;
      }
    }
    if (!stream.PatchAt(
          serio::ByteOffset { 0 }, std::as_bytes(std::span { &header, 1 }))) {
      LOG_F(WARNING, "failed to write persistent cache snapshot");
      return false;
    }
    return true;
  }
} // namespace

ScriptCompilationService::ScriptCompilationService(
  const observer_ptr<co::ThreadPool> thread_pool,
  std::filesystem::path persistent_cache_path,
  const core::meta::scripting::ScriptCompileMode compile_mode)
  : thread_pool_(thread_pool)
  , l1_cache_(kL1ByteBudget)
  , persistent_cache_path_(std::move(persistent_cache_path))
  , compile_mode_(compile_mode)
{
  l1_cache_.GetPolicy().SetCostFunction([](const TypeErased& value) -> size_t {
    const auto blob = As<ScriptBytecodeBlob>(value);
    return blob ? std::max<size_t>(1, blob->Size()) : 1;
  });

  if (!persistent_cache_path_.empty()) {
    auto load_failed = false;
    {
      std::error_code ec {};
      const auto exists = std::filesystem::exists(persistent_cache_path_, ec);
      if (ec) {
        load_failed = true;
      } else if (exists) {
        if (auto file = serio::OpenPublishedFile(persistent_cache_path_)) {
          if (const auto entries = ReadPersistentIndex(*file)) {
            for (const auto& entry : *entries) {
              persistent_index_.insert_or_assign(CompileKey { entry.key },
                PersistentIndexEntry {
                  .data_offset = entry.data_offset,
                  .data_size = entry.data_size,
                  .language = entry.language,
                  .compression = entry.compression,
                  .origin = entry.origin,
                  .content_hash = entry.content_hash,
                  .payload_checksum = entry.payload_checksum,
                });
            }
          } else {
            load_failed = true;
          }
        } else {
          load_failed = true;
        }
      }
    }
    if (load_failed) {
      LOG_F(WARNING, "persistent cache invalid, falling back to empty cache");
      persistent_index_.clear();
    } else if (!persistent_index_.empty()) {
      LOG_F(
        INFO, "persistent cache loaded (entries={})", persistent_index_.size());
    }
  }

  LOG_F(INFO, "compilation service initialized (thread_pool={})",
    thread_pool_ ? "yes" : "no");
}

auto ScriptCompilationService::ActivateAsync(co::TaskStarted<> started)
  -> co::Co<>
{
  return co::OpenNursery(nursery_, std::move(started));
}

auto ScriptCompilationService::Run() -> void
{
  active_.store(true, std::memory_order_release);
}

auto ScriptCompilationService::Stop() -> void
{
  active_.store(false, std::memory_order_release);
  LOG_F(INFO, "shutdown requested");

  // Ensure all pending compilations are persisted before stopping
  FlushPersistentCache();

  size_t subscribers_cleared = 0;
  size_t completions_cleared = 0;
  {
    std::scoped_lock lock(subscribers_mutex_);
    for (const auto& [_, list] : subscribers_) {
      subscribers_cleared += list.size();
    }
    subscribers_.clear();
  }
  {
    std::scoped_lock lock(completions_mutex_);
    completions_cleared = pending_completions_.size();
    pending_completions_.clear();
  }
  {
    std::scoped_lock lock(in_flight_mutex_);
    in_flight_.clear();
  }
  {
    std::scoped_lock lock(l1_cache_mutex_);
    l1_cache_.Clear();
  }
  {
    std::scoped_lock lock(compilers_mutex_);
    compilers_.clear();
  }
  if (nursery_ != nullptr) {
    nursery_->Cancel();
  }

  const auto l1_hits = l1_hits_.load(std::memory_order_relaxed);
  const auto l2_hits = l2_hits_.load(std::memory_order_relaxed);
  const auto compile_started = compile_started_.load(std::memory_order_relaxed);
  const auto compile_succeeded
    = compile_succeeded_.load(std::memory_order_relaxed);
  const auto compile_failed = compile_failed_.load(std::memory_order_relaxed);
  const auto latency_samples
    = compile_latency_samples_.load(std::memory_order_relaxed);
  const auto latency_total_us
    = compile_latency_total_us_.load(std::memory_order_relaxed);
  const auto latency_max_us
    = compile_latency_max_us_.load(std::memory_order_relaxed);
  const auto latency_avg_us
    = latency_samples == 0 ? 0 : (latency_total_us / latency_samples);

  LOG_SCOPE_F(INFO, "Compilation Statistics");
  LOG_F(INFO, "subscribers cleared       : {}", subscribers_cleared);
  LOG_F(INFO, "completions cleared       : {}", completions_cleared);
  LOG_F(INFO, "l1 hits                   : {}", l1_hits);
  LOG_F(INFO, "l2 hits                   : {}", l2_hits);
  LOG_F(INFO, "compile started           : {}", compile_started);
  LOG_F(INFO, "compile succeeded         : {}", compile_succeeded);
  LOG_F(INFO, "compile failed            : {}", compile_failed);
  LOG_F(INFO, "compile latency samples   : {}", latency_samples);
  LOG_F(INFO, "compile latency avg       : {} us", latency_avg_us);
  LOG_F(INFO, "compile latency max       : {} us", latency_max_us);
  LOG_F(INFO, "compile latency total     : {} us", latency_total_us);
}

auto ScriptCompilationService::IsRunning() const -> bool
{
  return nursery_ != nullptr;
}

auto ScriptCompilationService::RegisterCompiler(
  std::shared_ptr<const IScriptCompiler> compiler) -> bool
{
  if (!compiler) {
    return false;
  }
  std::scoped_lock lock(compilers_mutex_);
  const auto language = compiler->Language();
  const auto inserted
    = compilers_.insert_or_assign(language, std::move(compiler)).second;
  LOG_F(INFO, "compiler registered (language={})", language);
  return inserted;
}

auto ScriptCompilationService::UnregisterCompiler(
  const data::pak::scripting::ScriptLanguage language) -> bool
{
  std::scoped_lock lock(compilers_mutex_);
  const auto erased = compilers_.erase(language) > 0;
  if (erased) {
    LOG_F(INFO, "compiler unregistered (language={})", language);
  }
  return erased;
}

auto ScriptCompilationService::HasCompiler(
  const data::pak::scripting::ScriptLanguage language) const -> bool
{
  std::scoped_lock lock(compilers_mutex_);
  return compilers_.contains(language);
}

auto ScriptCompilationService::CompileAsync(Request request) -> co::Co<Result>
{
  if (!active_.load(std::memory_order_acquire)) {
    co_return Result {
      .success = false,
      .bytecode = nullptr,
      .diagnostics = { ServiceDiagnostic(DiagnosticCode::kCompileStopped,
        "compilation stopped because the compilation service is shut down",
        request.source),
      },
    };
  }

  const auto compile_key = request.compile_key;
  if (auto bytecode = FindCompiled(compile_key); bytecode != nullptr) {
    auto cached = Result {};
    cached.success = true;
    cached.bytecode = std::move(bytecode);
    EnqueueCompletion(compile_key, cached);
    co_return cached;
  }
  DLOG_F(3, "compile cache miss (key={})", compile_key);

  co::Shared<co::Co<Result>> shared;
  {
    std::scoped_lock lock(in_flight_mutex_);
    if (const auto it = in_flight_.find(compile_key); it != in_flight_.end()) {
      shared = it->second;
      DLOG_F(2, "joining in-flight compile request (key={})", compile_key);
    } else {
      const auto compile_mode = request.compile_mode;
      auto source = std::move(request.source);
      compile_started_.fetch_add(1, std::memory_order_relaxed);
      LOG_F(INFO,
        "Script change detected, recompiling (key={}, language={}, mode={}, "
        "source_size={})",
        compile_key, source.Language(), compile_mode, source.Size());
      auto op
        = ExecuteCompileRequest(compile_key, std::move(source), compile_mode);

      shared = co::Shared(std::move(op));
      in_flight_.insert_or_assign(compile_key, shared);
    }
  }

  co_return co_await shared;
}

auto ScriptCompilationService::CompileNow(Request request) -> Result
{
  const auto compile_key = request.compile_key;
  if (auto bytecode = FindCompiled(compile_key); bytecode != nullptr) {
    auto cached = Result {};
    cached.success = true;
    cached.bytecode = std::move(bytecode);
    return cached;
  }

  const auto compiler = FindCompiler(request.source.Language());
  if (compiler == nullptr) {
    return MakeNoCompilerResult(request.source);
  }
  compile_started_.fetch_add(1, std::memory_order_relaxed);
  LOG_F(INFO, "compiling at once (key={}, source_size={})", compile_key,
    request.source.Size());
  const auto started_at = std::chrono::steady_clock::now();
  auto result
    = compiler->Compile(std::move(request.source), request.compile_mode);
  TakeResult(
    compile_key, result, std::chrono::steady_clock::now() - started_at);
  return result;
}

auto ScriptCompilationService::FindCompiled(const CompileKey compile_key)
  -> std::shared_ptr<const ScriptBytecodeBlob>
{
  if (auto bytecode = TryGetCachedBytecode(compile_key); bytecode != nullptr) {
    l1_hits_.fetch_add(1, std::memory_order_relaxed);
    DLOG_F(2, "compile cache hit (key={}, bytecode_size={})", compile_key,
      bytecode->Size());
    return bytecode;
  }
  if (auto bytecode = TryGetPersistentBytecode(compile_key);
    bytecode != nullptr) {
    l2_hits_.fetch_add(1, std::memory_order_relaxed);
    StoreCachedBytecode(compile_key, bytecode);
    DLOG_F(2, "persistent cache hit (key={}, bytecode_size={})", compile_key,
      bytecode->Size());
    return bytecode;
  }
  return nullptr;
}

auto ScriptCompilationService::InFlightCount() const -> size_t
{
  std::scoped_lock lock(in_flight_mutex_);
  return in_flight_.size();
}

auto ScriptCompilationService::GetCounters() const noexcept -> Counters
{
  return Counters {
    .l1_hits = l1_hits_.load(std::memory_order_relaxed),
    .l2_hits = l2_hits_.load(std::memory_order_relaxed),
    .compile_started = compile_started_.load(std::memory_order_relaxed),
    .compile_succeeded = compile_succeeded_.load(std::memory_order_relaxed),
    .compile_failed = compile_failed_.load(std::memory_order_relaxed),
    .compile_latency_samples
    = compile_latency_samples_.load(std::memory_order_relaxed),
    .compile_latency_total_us
    = compile_latency_total_us_.load(std::memory_order_relaxed),
    .compile_latency_max_us
    = compile_latency_max_us_.load(std::memory_order_relaxed),
  };
}

auto ScriptCompilationService::Subscribe(const CompileKey compile_key,
  CompletionSubscriber subscriber) -> SubscriptionHandle
{
  if (!subscriber) {
    LOG_F(WARNING, "ignoring empty compilation subscriber");
    return {};
  }
  std::scoped_lock lock(subscribers_mutex_);
  const auto subscriber_id = next_subscriber_id_++;
  subscribers_[compile_key].emplace_back(subscriber_id, std::move(subscriber));
  LOG_F(INFO, "subscriber attached (key={}, subscriber={})", compile_key,
    subscriber_id);
  return SubscriptionHandle {
    .compile_key = compile_key,
    .subscriber_id = subscriber_id,
  };
}

auto ScriptCompilationService::Unsubscribe(const SubscriptionHandle& handle)
  -> bool
{
  std::scoped_lock lock(subscribers_mutex_);
  if (const auto it = subscribers_.find(handle.compile_key);
    it != subscribers_.end()) {
    auto& list = it->second;
    const auto before = list.size();
    std::erase_if(list, [&handle](const auto& entry) -> bool {
      return entry.first == handle.subscriber_id;
    });
    const auto removed = (list.size() != before);
    if (list.empty()) {
      subscribers_.erase(it);
    }
    if (removed) {
      LOG_F(INFO, "subscriber detached (key={}, subscriber={})",
        handle.compile_key, handle.subscriber_id);
    }
    return removed;
  }
  return false;
}

auto ScriptCompilationService::AcquireForSlot(
  Request request, SlotAcquireCallbacks callbacks) -> SlotAcquireHandle
{
  const auto compile_key = request.compile_key;
  auto subscription = Subscribe(compile_key,
    [callbacks = std::move(callbacks)](const Result& result) -> void {
      if (result.success && result.bytecode != nullptr) {
        if (callbacks.on_ready) {
          callbacks.on_ready(result.bytecode);
        }
        return;
      }

      if (callbacks.on_failed) {
        callbacks.on_failed(result.diagnostics);
      }
    });

  SlotAcquireHandle handle {
    .placeholder = {},
    .subscription = subscription,
    .request = std::nullopt,
  };

  if (nursery_ != nullptr) {
    nursery_->Start(&ScriptCompilationService::KickoffCompileRequest, this,
      std::move(request));
  } else {
    LOG_F(ERROR, "compile request not started because service is not active");
    handle.request = std::optional<Request> { std::move(request) };
  }

  return handle;
}

auto ScriptCompilationService::OnFrameStart(engine::EngineTag /*tag*/) -> void
{
  if (!active_.load(std::memory_order_acquire)) {
    return;
  }
  DrainCompletions();
}

auto ScriptCompilationService::SetCacheBudget(const size_t budget_bytes) -> void
{
  std::scoped_lock lock(l1_cache_mutex_);
  l1_cache_.SetBudget(budget_bytes);
}

auto ScriptCompilationService::SetDeferredPersistence(const bool enabled)
  -> void
{
  const bool was_enabled = deferred_persistence_enabled_.exchange(
    enabled, std::memory_order_acq_rel);
  if (was_enabled && !enabled) {
    FlushPersistentCache();
  }
}

auto ScriptCompilationService::RegisterConsoleBindings(
  const observer_ptr<console::Console> console) -> void
{
  if (!console) {
    return;
  }

  (void)console->RegisterCVar(console::CVarDefinition {
    .name = "scripting.cache_budget_mb",
    .help = "Script bytecode L1 memory cache budget in MB",
    .unit = std::string(data::units::kMebibyte),
    .default_value = static_cast<int64_t>(kL1ByteBudget / kBytesPerMebibyte),
    .flags = console::CVarFlags::kArchive,
  });

  (void)console->RegisterCVar(console::CVarDefinition {
    .name = "scripting.deferred_persistence",
    .help = "If true, bytecode cache writes are batched and deferred",
    .default_value = true,
    .flags = console::CVarFlags::kArchive,
  });
}

auto ScriptCompilationService::RegisterCommands(
  const observer_ptr<commands::CommandRegistry> registry) -> void
{
  if (registry == nullptr) {
    return;
  }
  static_cast<void>(registry->Register(commands::CommandDefinition {
    .name = "scripting.stats",
    .label = "Scripting Statistics",
    .help = "Print scripting compilation and cache statistics",
    .handler = [this](const commands::CommandArgs&,
                 const commands::CommandContext&) -> commands::CommandResult {
      const auto counters = GetCounters();
      const auto average_us = counters.compile_latency_samples == 0
        ? 0
        : counters.compile_latency_total_us / counters.compile_latency_samples;
      return commands::CommandResult::Success(
        fmt::format("found in memory: {}\n"
                    "found in the file: {}\n"
                    "compilations: {} started, {} succeeded, {} failed\n"
                    "time to compile: {} us on average, {} us at most",
          counters.l1_hits, counters.l2_hits, counters.compile_started,
          counters.compile_succeeded, counters.compile_failed, average_us,
          counters.compile_latency_max_us),
        nlohmann::json {
          { "found_in_memory", counters.l1_hits },
          { "found_in_file", counters.l2_hits },
          { "compilations_started", counters.compile_started },
          { "compilations_succeeded", counters.compile_succeeded },
          { "compilations_failed", counters.compile_failed },
          { "average_us", average_us },
          { "longest_us", counters.compile_latency_max_us },
        });
    },
  }));

  static_cast<void>(registry->Register(commands::CommandDefinition {
    .name = "scripting.flush_cache",
    .label = "Flush Script Cache",
    .help = "Manually trigger a flush of the persistent bytecode cache",
    .handler = [this](const commands::CommandArgs&,
                 const commands::CommandContext&) -> commands::CommandResult {
      FlushPersistentCache();
      return {
        .status = commands::ExecutionStatus::kOk,
        .output = "Script cache flushed",
      };
    },
  }));
}

auto ScriptCompilationService::ApplyConsoleCVars(
  const console::Console& console) -> void
{
  auto budget_mb = static_cast<int64_t>(kL1ByteBudget / kBytesPerMebibyte);
  if (console.TryGetCVarValue<int64_t>(
        "scripting.cache_budget_mb", budget_mb)) {
    SetCacheBudget(static_cast<size_t>(budget_mb) * kBytesPerMebibyte);
  }

  bool deferred = true;
  if (console.TryGetCVarValue<bool>(
        "scripting.deferred_persistence", deferred)) {
    SetDeferredPersistence(deferred);
  }
}

auto ScriptCompilationService::ExecuteCompileRequest(
  const CompileKey compile_key, ScriptSourceBlob source,
  const core::meta::scripting::ScriptCompileMode compile_mode) -> co::Co<Result>
{
  auto erase = ScopeGuard([this, compile_key] noexcept -> void {
    std::scoped_lock lock(in_flight_mutex_);
    in_flight_.erase(compile_key);
  });

  const auto started_at = std::chrono::steady_clock::now();
  auto result = co_await CompileOnWorkerThread(std::move(source), compile_mode);
  TakeResult(
    compile_key, result, std::chrono::steady_clock::now() - started_at);
  EnqueueCompletion(compile_key, result);
  co_return result;
}

auto ScriptCompilationService::TakeResult(const CompileKey compile_key,
  const Result& result, const std::chrono::steady_clock::duration latency)
  -> void
{
  const auto latency_us = static_cast<uint64_t>(
    std::chrono::duration_cast<std::chrono::microseconds>(latency).count());
  compile_latency_samples_.fetch_add(1, std::memory_order_relaxed);
  compile_latency_total_us_.fetch_add(latency_us, std::memory_order_relaxed);
  auto observed_max = compile_latency_max_us_.load(std::memory_order_relaxed);
  while (latency_us > observed_max
    && !compile_latency_max_us_.compare_exchange_weak(
      observed_max, latency_us, std::memory_order_relaxed)) { }

  if (result.success && result.bytecode != nullptr) {
    compile_succeeded_.fetch_add(1, std::memory_order_relaxed);
    StorePersistentBytecode(compile_key, result.bytecode);
    StoreCachedBytecode(compile_key, result.bytecode);
    LOG_F(INFO, "compile succeeded (key={}, bytecode_size={}, latency_us={})",
      compile_key, result.bytecode->Size(), latency_us);
  } else {
    compile_failed_.fetch_add(1, std::memory_order_relaxed);
    LOG_F(ERROR, "compile failed (key={}, diagnostics={}, latency_us={})",
      compile_key, result.diagnostics.size(), latency_us);
    for (const auto& diagnostic : result.diagnostics) {
      LOG_F(ERROR, "  {}", FormatSummary(diagnostic));
    }
  }
}

auto ScriptCompilationService::KickoffCompileRequest(Request request)
  -> co::Co<>
{
  (void)co_await CompileAsync(std::move(request));
  co_return;
}

auto ScriptCompilationService::CompileOnWorkerThread(ScriptSourceBlob source,
  const core::meta::scripting::ScriptCompileMode compile_mode) const
  -> co::Co<Result>
{
  const auto language = source.Language();
  if (const auto compiler = FindCompiler(language)) {
    if (thread_pool_) {
      DLOG_F(2, "dispatching compile to worker (language={}, source_size={})",
        language, source.Size());
      co_return co_await thread_pool_->Run(
        [compiler, compile_mode](ScriptSourceBlob source_blob) -> Result {
          DLOG_F(
            3, "worker invoking compiler (source_size={})", source_blob.Size());
          return compiler->Compile(std::move(source_blob), compile_mode);
        },
        std::move(source));
    }

    DLOG_F(2, "thread pool unavailable, compiling inline");
    LOG_F(INFO, "invoking compiler inline (language={}, source_size={})",
      language, source.Size());
    co_return compiler->Compile(std::move(source), compile_mode);
  }

  co_return MakeNoCompilerResult(source);
}

auto ScriptCompilationService::FindCompiler(
  const data::pak::scripting::ScriptLanguage language) const
  -> std::shared_ptr<const IScriptCompiler>
{
  std::scoped_lock lock(compilers_mutex_);
  const auto it = compilers_.find(language);
  return it != compilers_.end() ? it->second : nullptr;
}

auto ScriptCompilationService::TryGetCachedBytecode(
  const CompileKey compile_key) -> std::shared_ptr<const ScriptBytecodeBlob>
{
  std::scoped_lock lock(l1_cache_mutex_);
  auto cached = l1_cache_.Acquire<ScriptBytecodeBlob>(
    compile_key.get(), oxygen::CheckoutOwner::kInternal);
  if (!cached) {
    return nullptr;
  }
  static_cast<void>(l1_cache_.Release(std::move(cached->ticket)));
  return std::move(cached->value);
}

auto ScriptCompilationService::StoreCachedBytecode(const CompileKey compile_key,
  const std::shared_ptr<const ScriptBytecodeBlob>& bytecode) -> void
{
  if (bytecode == nullptr || bytecode->IsEmpty()) {
    return;
  }

  auto mutable_view = std::const_pointer_cast<ScriptBytecodeBlob>(bytecode);

  std::scoped_lock lock(l1_cache_mutex_);
  if (!l1_cache_.Store(compile_key.get(), mutable_view)
    && !l1_cache_.Replace(compile_key.get(), mutable_view)) {
    LOG_F(WARNING, "cache store skipped (key={})", compile_key);
  }
}

auto ScriptCompilationService::TryGetPersistentBytecode(
  const CompileKey compile_key) -> std::shared_ptr<const ScriptBytecodeBlob>
{
  if (persistent_cache_path_.empty()) {
    return nullptr;
  }

  // Keep this process's index and file publication coherent for the whole read.
  // Another process may replace the shared file; its shifted offsets are caught
  // by the key-bound payload checksum before any bytes reach the VM.
  std::scoped_lock lock(persistent_cache_mutex_);
  const auto it = persistent_index_.find(compile_key);
  if (it == persistent_index_.end()) {
    return nullptr;
  }
  const auto entry = it->second;

  const auto file = serio::OpenPublishedFile(persistent_cache_path_);
  if (!file) {
    LOG_F(WARNING, "persistent cache unavailable on read");
    return nullptr;
  }
  auto payload = ReadPayload(*file, compile_key.get(), entry);
  if (!payload.has_value()) {
    LOG_F(WARNING, "persistent cache entry invalidated (key={})", compile_key);
    persistent_index_.erase(compile_key);
    return nullptr;
  }

  return MakePersistentBytecodeBlob(std::move(*payload), entry.language,
    entry.compression, entry.content_hash, entry.origin);
}

auto ScriptCompilationService::StorePersistentBytecode(
  const CompileKey compile_key,
  std::shared_ptr<const ScriptBytecodeBlob> bytecode) -> void
{
  if (persistent_cache_path_.empty() || bytecode == nullptr
    || bytecode->IsEmpty()) {
    return;
  }

  {
    std::scoped_lock lock(persistent_cache_mutex_);
    pending_persistence_.insert_or_assign(compile_key, std::move(bytecode));
    cache_dirty_.store(true, std::memory_order_relaxed);
    DLOG_F(2, "bytecode queued for persistence (key={})", compile_key);
  }
  if (!deferred_persistence_enabled_.load(std::memory_order_acquire)) {
    FlushPersistentCache();
  }
}

auto ScriptCompilationService::FlushPersistentCache() -> void
{
  // Serialize snapshot capture through acknowledgement while allowing new
  // compilations to queue results between the short cache-state lock sections.
  std::scoped_lock flush_lock(persistent_flush_mutex_);
  if (!cache_dirty_.load(std::memory_order_relaxed)
    || persistent_cache_path_.empty()) {
    return;
  }

  LOG_F(INFO, "flushing persistent script cache to disk");

  std::vector<std::pair<CompileKey, std::shared_ptr<const ScriptBytecodeBlob>>>
    snapshot {};
  {
    std::scoped_lock lock(persistent_cache_mutex_);
    snapshot.reserve(persistent_index_.size() + pending_persistence_.size());

    const auto file = serio::OpenPublishedFile(persistent_cache_path_);
    // Load all current entries that aren't being overridden by pending ones
    for (const auto& [key, entry] : persistent_index_) {
      if (pending_persistence_.contains(key)) {
        continue;
      }
      if (!file) {
        break;
      }
      auto payload = ReadPayload(*file, key.get(), entry);
      if (!payload.has_value()) {
        continue;
      }
      snapshot.emplace_back(key,
        MakePersistentBytecodeBlob(std::move(*payload), entry.language,
          entry.compression, entry.content_hash, entry.origin));
    }

    // Keep pending ownership until publication succeeds, so failed I/O can
    // be retried without losing the compiled result.
    for (const auto& [key, bytecode] : pending_persistence_) {
      snapshot.emplace_back(key, bytecode);
    }
  }

  if (PersistCacheSnapshot(snapshot)) {
    std::scoped_lock lock(persistent_cache_mutex_);
    for (const auto& [key, bytecode] : snapshot) {
      const auto pending = pending_persistence_.find(key);
      // A newer result queued while this snapshot was publishing still needs
      // its own flush. Clear only the exact result that reached disk.
      if (pending != pending_persistence_.end()
        && pending->second == bytecode) {
        pending_persistence_.erase(pending);
      }
    }
    cache_dirty_.store(
      !pending_persistence_.empty(), std::memory_order_relaxed);
  }
}

auto ScriptCompilationService::PersistCacheSnapshot(const std::vector<
  std::pair<CompileKey, std::shared_ptr<const ScriptBytecodeBlob>>>& snapshot)
  -> bool
{
  if (persistent_cache_path_.empty()) {
    return false;
  }

  std::scoped_lock lock(persistent_cache_mutex_);
  auto sorted_snapshot = snapshot;
  if (sorted_snapshot.size() > std::numeric_limits<uint32_t>::max()) {
    LOG_F(WARNING, "persistent cache snapshot has too many entries");
    return false;
  }

  std::ranges::sort(sorted_snapshot, [](const auto& a, const auto& b) -> bool {
    return a.first.get() < b.first.get();
  });

  std::error_code ec {};
  const auto parent_path = persistent_cache_path_.parent_path();
  if (!parent_path.empty()) {
    std::filesystem::create_directories(parent_path, ec);
    if (ec) {
      LOG_F(
        WARNING, "failed to create persistent cache directory: {}", ec.value());
      return false;
    }
  }

  // The writer owns a unique sibling, including against publishers in other
  // processes that share the same engine cache path; dropping it removes it.
  auto writer = serio::AtomicFileWriter::Create(persistent_cache_path_);
  if (!writer) {
    LOG_F(WARNING, "failed to open temporary persistent cache file");
    return false;
  }

  std::vector<PersistentCacheEntry> index_entries;
  if (!WritePersistentCache(writer->Stream(), sorted_snapshot, index_entries)) {
    return false;
  }

  const auto commit = std::move(*writer).Commit();
  if (!commit) {
    LOG_F(WARNING, "failed to publish persistent cache file: {}",
      commit.error().message());
    return false;
  }
  if (commit->durability_error) {
    LOG_F(WARNING, "persistent cache file published but not made durable: {}",
      commit->durability_error.message());
  }

  persistent_index_.clear();
  for (const auto& entry : index_entries) {
    persistent_index_.insert_or_assign(CompileKey { entry.key },
      PersistentIndexEntry {
        .data_offset = entry.data_offset,
        .data_size = entry.data_size,
        .language = entry.language,
        .compression = entry.compression,
        .origin = entry.origin,
        .content_hash = entry.content_hash,
        .payload_checksum = entry.payload_checksum,
      });
  }
  return true;
}

auto ScriptCompilationService::EnqueueCompletion(
  const CompileKey compile_key, const Result& result) -> void
{
  if (!active_.load(std::memory_order_acquire)) {
    return;
  }
  std::scoped_lock lock(completions_mutex_);
  DLOG_F(
    3, "queue completion (key={}, success={})", compile_key, result.success);
  pending_completions_.emplace_back(compile_key, result);
}

auto ScriptCompilationService::DrainCompletions() -> void
{
  std::vector<std::pair<CompileKey, Result>> completions;
  {
    std::scoped_lock lock(completions_mutex_);
    completions.swap(pending_completions_);
  }
  if (!completions.empty()) {
    LOG_F(
      INFO, "dispatching compile completions (count={})", completions.size());
  }

  for (const auto& [compile_key, result] : completions) {
    std::vector<CompletionSubscriber> subscribers;
    {
      std::scoped_lock lock(subscribers_mutex_);
      if (const auto it = subscribers_.find(compile_key);
        it != subscribers_.end()) {
        subscribers.reserve(it->second.size());
        for (auto& entry : it->second) {
          subscribers.push_back(std::move(entry.second));
        }
        subscribers_.erase(it);
      }
    }
    for (const auto& subscriber : subscribers) {
      subscriber(result);
    }
  }
}

} // namespace oxygen::scripting
