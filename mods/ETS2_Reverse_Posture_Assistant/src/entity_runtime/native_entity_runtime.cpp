#include <windows.h>
#include <bcrypt.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

#include <scssdk_telemetry.h>
#include <common\scssdk_telemetry_common_configs.h>
#include <common\scssdk_telemetry_truck_common_channels.h>
#include <common\scssdk_telemetry_trailer_common_channels.h>
#include <MinHook.h>

#include "build_profiles.hpp"
#include "..\world_runtime\reverse_kinematics.hpp"

namespace
{
using CommandDispatch = bool(__fastcall *)(const char *const *, int);
CommandDispatch original_command_dispatch = nullptr;
std::atomic<bool> quit_requested{false};
void release_prediction_models_before_quit();

std::atomic<bool> native_ready{false};
std::atomic<bool> frames_available{false};
std::atomic<bool> render_fault{false};
bool minhook_owned = false;
std::atomic<unsigned> callbacks_active{0};

// Track calls through the original functions as well as our own work.
struct CallbackScope
{
    CallbackScope() { callbacks_active.fetch_add(1, std::memory_order_acq_rel); }
    ~CallbackScope() { callbacks_active.fetch_sub(1, std::memory_order_acq_rel); }
};

bool __fastcall hooked_command_dispatch(const char *const *command, int mode)
{
    CallbackScope scope;
    if (native_ready.load(std::memory_order_acquire) &&
        command && *command && std::strcmp(*command, "quit") == 0 &&
        !quit_requested.exchange(true, std::memory_order_acq_rel))
        release_prediction_models_before_quit();
    return original_command_dispatch(command, mode);
}

// Prism runtime positions use 512-metre floating-origin cells.
constexpr float sector_size = 512.0f;

#pragma pack(push, 1)
struct PrismTransform
{
    float x;
    float y;
    float z;
    std::int16_t sector_x;
    std::int16_t sector_z;
    float qw;
    float qx;
    float qy;
    float qz;
};
#pragma pack(pop)
static_assert(sizeof(PrismTransform) == 32);

constexpr std::size_t maximum_config_wheels = 32;
constexpr std::uintptr_t truck_wheel_on_ground_context = 0x1000;
constexpr std::uintptr_t truck_wheel_lift_context = 0x1100;
constexpr std::uintptr_t truck_wheel_steering_context = 0x1200;
constexpr std::uintptr_t truck_wheel_suspension_context = 0x1300;
constexpr std::uintptr_t trailer_wheel_on_ground_context = 0x2000;
constexpr std::uintptr_t trailer_wheel_lift_context = 0x2100;
constexpr std::uintptr_t trailer_wheel_steering_context = 0x2200;
constexpr std::uintptr_t trailer_wheel_suspension_context = 0x2300;

struct WheelConfiguration
{
    scs_value_fvector_t position{};
    bool position_valid = false;
    bool steerable = false;
    bool steerable_valid = false;
    bool liftable = false;
    bool liftable_valid = false;
    float radius = 0.0f;
    bool radius_valid = false;
};

struct WheelTelemetry
{
    bool on_ground = true;
    bool on_ground_valid = false;
    float lift = 0.0f;
    bool lift_valid = false;
    float steering = 0.0f;
    bool steering_valid = false;
    float suspension_deflection = 0.0f;
    bool suspension_deflection_valid = false;
};

struct VehicleConfiguration
{
    scs_value_fvector_t hook{};
    bool hook_valid = false;
    scs_u32_t wheel_count = 0;
    std::array<WheelConfiguration, maximum_config_wheels> wheels{};
};

struct Telemetry
{
    scs_value_dplacement_t truck{};
    scs_value_dplacement_t trailer{};
    VehicleConfiguration truck_configuration{};
    VehicleConfiguration trailer_configuration{};
    std::array<WheelTelemetry, maximum_config_wheels> truck_wheels{};
    std::array<WheelTelemetry, maximum_config_wheels> trailer_wheels{};
    float steering = 0.0f;
    std::int32_t gear = 0;
    bool truck_valid = false;
    bool trailer_valid = false;
    bool trailer_connected = false;
    bool driving = false;
};

using ModelLoad = std::uint64_t *(__fastcall *)(std::uint64_t *, const char **,
                                                const std::uint64_t *, const std::uint64_t *, char);
using ModelTransfer = std::uint64_t *(__fastcall *)(std::uint64_t *, std::uint64_t *);
using ModelParameterInit = void(__fastcall *)(std::uint64_t *);
using SetTransform = void(__fastcall *)(std::uint64_t, const PrismTransform *);
using VehicleRenderDispatch = void(__fastcall *)(std::uint64_t,
                                                 std::uint64_t);

struct Engine
{
    std::uint8_t *base = nullptr;
    ModelLoad model_load = nullptr;
    ModelTransfer model_transfer = nullptr;
    ModelParameterInit model_parameter_init = nullptr;
    SetTransform set_transform = nullptr;
    VehicleRenderDispatch vehicle_render_dispatch = nullptr;
    CommandDispatch command_dispatch = nullptr;
};

VehicleRenderDispatch original_vehicle_render_dispatch = nullptr;
Telemetry telemetry;
std::mutex telemetry_configuration_mutex;
Engine engine;
scs_log_t game_log = nullptr;
std::filesystem::path log_path;

std::mutex log_mutex;
constexpr std::uintmax_t log_limit = 512 * 1024;
constexpr std::size_t maximum_prediction_frames = 96;
struct PredictionFrame
{
    PrismTransform transform{};
    reverse_assist::BodyKind kind = reverse_assist::BodyKind::tractor;
};
struct PredictionFrameSet
{
    std::array<PredictionFrame, maximum_prediction_frames> frames{};
    std::size_t count = 0;
};
std::mutex prediction_frames_mutex;
PredictionFrameSet prediction_frames;
std::array<std::uint64_t *, maximum_prediction_frames>
    tractor_prediction_models{};
std::array<std::uint64_t *, maximum_prediction_frames>
    trailer_prediction_models{};
std::mutex prediction_models_mutex;
std::atomic<bool> independent_frame_render_disabled{};
std::atomic<bool> first_draw_pending{true};
std::atomic<bool> first_draw_complete{};
bool fault_reported = false;
bool unsafe_render_independent_prediction_frames(
    std::uint64_t render_context);

void log_line(const std::string &text, scs_log_type_t type = SCS_LOG_TYPE_message)
{
    if (game_log) game_log(type, text.c_str());
    if (log_path.empty()) return;
    std::lock_guard lock(log_mutex);
    std::error_code error;
    const auto size = std::filesystem::file_size(log_path, error);
    const auto mode = !error && size + text.size() + 2 > log_limit
        ? std::ios::trunc : std::ios::app;
    std::ofstream stream(log_path, mode);
    stream << text << '\n';
}

void __fastcall hooked_vehicle_render_dispatch(
    std::uint64_t wrapper, std::uint64_t render_context)
{
    CallbackScope scope;
    original_vehicle_render_dispatch(wrapper, render_context);
    // Forward driving should not lock the model pool or copy frame buffers.
    if (!frames_available.load(std::memory_order_acquire) ||
        !native_ready.load(std::memory_order_acquire) ||
        independent_frame_render_disabled.load(std::memory_order_acquire) ||
        render_fault.load(std::memory_order_acquire))
        return;
    if (!unsafe_render_independent_prediction_frames(render_context))
    {
        render_fault.store(true, std::memory_order_release);
        independent_frame_render_disabled.store(true, std::memory_order_release);
    }
}

void report_hook_error(const char *operation, MH_STATUS status)
{
    log_line(std::string("[reverse-entity] ") + operation + ": " +
             MH_StatusToString(status), SCS_LOG_TYPE_error);
}

bool remove_native_hooks()
{
    native_ready.store(false, std::memory_order_release);
    if (!minhook_owned) return true;
    // This statically linked MinHook instance contains only this DLL's hooks.
    // Disable both before releasing trampolines, including partial installs.
    auto status = MH_DisableHook(MH_ALL_HOOKS);
    if (status != MH_OK)
    {
        report_hook_error("Disabling native hooks", status);
        status = MH_DisableHook(MH_ALL_HOOKS);
        if (status != MH_OK)
        {
            report_hook_error("Disabling native hooks (retry)", status);
            return false;
        }
    }
    // A shutdown callback can be nested inside the original quit handler.
    // Never wait for that same handler or free a trampoline while in use.
    if (callbacks_active.load(std::memory_order_acquire) != 0)
    {
        log_line("[reverse-entity] Hooks disabled. Retaining active callback storage until process exit.",
                 SCS_LOG_TYPE_warning);
        return false;
    }
    status = MH_Uninitialize();
    if (status != MH_OK)
    {
        report_hook_error("MinHook cleanup", status);
        return false;
    }
    minhook_owned = false;
    original_command_dispatch = nullptr;
    original_vehicle_render_dispatch = nullptr;
    return true;
}

bool install_native_hooks()
{
    const auto status = MH_Initialize();
    if (status != MH_OK)
    {
        report_hook_error("MinHook initialization", status);
        return false;
    }
    minhook_owned = true;
    const auto create = [](auto target, auto callback, auto &original, const char *name) {
        LPVOID trampoline = nullptr;
        const auto result = MH_CreateHook(reinterpret_cast<LPVOID>(target),
            reinterpret_cast<LPVOID>(callback), &trampoline);
        if (result != MH_OK)
        {
            report_hook_error(name, result);
            return false;
        }
        original = reinterpret_cast<decltype(target)>(trampoline);
        return true;
    };
    if (!create(engine.command_dispatch, &hooked_command_dispatch,
                original_command_dispatch, "command_dispatch") ||
        !create(engine.vehicle_render_dispatch, &hooked_vehicle_render_dispatch,
                original_vehicle_render_dispatch, "vehicle_render_dispatch"))
    {
        remove_native_hooks();
        return false;
    }
    const auto enabled = MH_EnableHook(MH_ALL_HOOKS);
    if (enabled != MH_OK)
    {
        report_hook_error("Enabling native hooks", enabled);
        remove_native_hooks();
        return false;
    }
    native_ready.store(true, std::memory_order_release);
    log_line("[reverse-entity] MinHook 1.3.4 active: vehicle rendering and quit cleanup.");
    return true;
}

std::string sha256_file(const std::filesystem::path &path)
{
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    DWORD object_size = 0;
    DWORD received = 0;
    std::vector<std::uint8_t> object;
    std::array<std::uint8_t, 32> digest{};
    std::ifstream stream(path, std::ios::binary);
    if (!stream ||
        BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0 ||
        BCryptGetProperty(algorithm, BCRYPT_OBJECT_LENGTH,
                          reinterpret_cast<PUCHAR>(&object_size), sizeof(object_size),
                          &received, 0) != 0)
    {
        if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
        return {};
    }
    object.resize(object_size);
    if (BCryptCreateHash(algorithm, &hash, object.data(), object_size, nullptr, 0, 0) != 0)
    {
        BCryptCloseAlgorithmProvider(algorithm, 0);
        return {};
    }
    std::array<char, 1 << 16> buffer{};
    while (stream)
    {
        stream.read(buffer.data(), buffer.size());
        const auto count = static_cast<ULONG>(stream.gcount());
        if (count && BCryptHashData(hash, reinterpret_cast<PUCHAR>(buffer.data()), count, 0) != 0)
        {
            BCryptDestroyHash(hash);
            BCryptCloseAlgorithmProvider(algorithm, 0);
            return {};
        }
    }
    const auto status = BCryptFinishHash(hash, digest.data(),
                                         static_cast<ULONG>(digest.size()), 0);
    BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(algorithm, 0);
    if (stream.bad() || status != 0) return {};

    std::ostringstream output;
    output << std::uppercase << std::hex << std::setfill('0');
    for (const auto byte : digest) output << std::setw(2) << static_cast<unsigned>(byte);
    return output.str();
}

std::filesystem::path executable_path()
{
    std::wstring buffer(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    buffer.resize(length);
    return buffer;
}

std::size_t executable_image_size(const std::uint8_t *base)
{
    if (!base) return 0;
    __try
    {
        const auto *dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(base);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0)
            return 0;
        const auto *nt = reinterpret_cast<const IMAGE_NT_HEADERS64 *>(
            base + static_cast<std::size_t>(dos->e_lfanew));
        if (nt->Signature != IMAGE_NT_SIGNATURE ||
            nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC)
            return 0;
        return nt->OptionalHeader.SizeOfImage;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

bool initialize_engine(const std::filesystem::path &executable)
{

    const auto digest = sha256_file(executable);
    engine.base = reinterpret_cast<std::uint8_t *>(GetModuleHandleW(nullptr));
    const auto image_size = executable_image_size(engine.base);
    if (!engine.base || image_size == 0)
    {
        log_line("[reverse-entity] Compatibility disabled: executable image metadata is unavailable; telemetry-only mode active.",
                 SCS_LOG_TYPE_error);
        return false;
    }
    const auto signature_reader =
        [&](std::uintptr_t rva, const std::uint8_t *bytes,
            std::size_t size)
    {
        return rva <= image_size && size <= image_size - rva &&
               std::memcmp(engine.base + rva, bytes, size) == 0;
    };
    const auto &hooks = reverse_assist::compatibility::current_build.enabled_hooks;
    std::size_t failed_hook = hooks.size();

    const auto *active_build_profile = reverse_assist::compatibility::select_build_profile(
        digest, signature_reader, nullptr, &failed_hook);
    if (!active_build_profile)
    {
        std::ostringstream message;
        message << "[reverse-entity] Compatibility disabled: no BuildProfile matched sha256="
                << digest;
        if (failed_hook < hooks.size())
            message << " failed-enabled-hook="
                    << hooks[failed_hook].name;
        message << "; native hooks skipped, telemetry-only mode active.";
        log_line(message.str(), SCS_LOG_TYPE_warning);
        return false;
    }

    std::size_t failed_helper = 0;
    if (!reverse_assist::compatibility::engine_helper_signatures_match(
            *active_build_profile, signature_reader, &failed_helper))
    {
        const auto &helper = active_build_profile->engine_helpers[failed_helper];
        std::ostringstream message;
        message << "[reverse-entity] Compatibility disabled: "
                << active_build_profile->game_version
                << " helper signature changed at "
                << helper.name << " rva=0x" << std::hex << helper.rva
                << "; telemetry-only mode active.";
        log_line(message.str(), SCS_LOG_TYPE_warning);
        return false;
    }

    using namespace reverse_assist::compatibility;
    const auto *command = find_hook(*active_build_profile, HookId::command_dispatch);
    const auto *render = find_hook(*active_build_profile, HookId::vehicle_render_dispatch);
    const auto *load = find_engine_helper(*active_build_profile, EngineHelperId::model_load);
    const auto *transfer = find_engine_helper(*active_build_profile, EngineHelperId::model_transfer);
    const auto *init = find_engine_helper(*active_build_profile, EngineHelperId::model_parameter_init);
    const auto *transform = find_engine_helper(*active_build_profile, EngineHelperId::set_transform);
    if (!command || !render || !load || !transfer || !init || !transform) return false;
    engine.command_dispatch = reinterpret_cast<CommandDispatch>(engine.base + command->rva);
    engine.vehicle_render_dispatch = reinterpret_cast<VehicleRenderDispatch>(engine.base + render->rva);
    engine.model_load = reinterpret_cast<ModelLoad>(engine.base + load->rva);
    engine.model_transfer = reinterpret_cast<ModelTransfer>(engine.base + transfer->rva);
    engine.model_parameter_init = reinterpret_cast<ModelParameterInit>(engine.base + init->rva);
    engine.set_transform = reinterpret_cast<SetTransform>(engine.base + transform->rva);
    log_line("[reverse-entity] BuildProfile selected: id=" + std::string(active_build_profile->id) +
             " match=sha256 enabled-hooks=" + std::to_string(hooks.size()));
    return true;
}

PrismTransform make_transform(double x, double y, double z, double heading,
                              double elevation = 0.0)
{
    auto split_axis = [](double value, float &local, std::int16_t &sector) {
        long long cell = 0;
        if (value > sector_size)
            cell = static_cast<long long>(std::ceil((value - sector_size) / sector_size));
        else if (value < -sector_size)
            cell = static_cast<long long>(std::floor((value + sector_size) / sector_size));
        double remainder = value - static_cast<double>(cell) * sector_size;
        auto clamped_cell = std::clamp<long long>(cell, INT16_MIN, INT16_MAX);
        local = static_cast<float>(remainder);
        sector = static_cast<std::int16_t>(clamped_cell);
    };

    PrismTransform transform{};
    split_axis(x, transform.x, transform.sector_x);
    split_axis(z, transform.z, transform.sector_z);
    transform.y = static_cast<float>(y);
    const auto yaw_half = heading * 0.5;
    const auto elevation_half = elevation * 0.5;
    const double cy = std::cos(yaw_half);
    const double sy = std::sin(yaw_half);
    const double cp = std::cos(elevation_half);
    const double sp = std::sin(elevation_half);
    // Prism line models extend along local +Z.  Yaw first, then rotate around
    // local X so a positive elevation raises the segment's forward endpoint.
    transform.qw = static_cast<float>(cy * cp);
    transform.qx = static_cast<float>(-cy * sp);
    transform.qy = static_cast<float>(sy * cp);
    transform.qz = static_cast<float>(sy * sp);
    return transform;
}

std::uint64_t *unsafe_create_render_model(
    reverse_assist::BodyKind kind, const PrismTransform *initial_transform)
{
    if (!initial_transform || !native_ready.load(std::memory_order_acquire)) return nullptr;

    const char *path = kind == reverse_assist::BodyKind::tractor
        ? "/model/reverse_assist/sweep_edge_blue.pmd"
        : "/model/reverse_assist/sweep_edge.pmd";
    std::uint64_t output = 0;
    std::uint64_t owned = 0;
    const std::uint64_t default_look = 0;
    const std::uint64_t default_variant = 0;

    __try
    {
        // Build a complete model instance for every prediction pose.  It has
        // no vehicle/trailer parent and is submitted explicitly from the
        // vehicle render pass, so detaching a trailer cannot destroy it.
        engine.model_load(&output, &path, &default_variant, &default_look, 0);
        if (!output) return nullptr;
        engine.model_transfer(&owned, &output);
        if (!owned) return nullptr;

        auto *model = reinterpret_cast<std::uint64_t *>(owned);
        engine.model_parameter_init(model);
        engine.set_transform(reinterpret_cast<std::uint64_t>(model) + 0x10,
                             initial_transform);

        const auto vtable = *reinterpret_cast<std::uintptr_t **>(model);
        if (!vtable || !vtable[0x140 / sizeof(std::uintptr_t)])
            return nullptr;
        const auto finalize =
            reinterpret_cast<void(__fastcall *)(std::uint64_t *)>(
                vtable[0x140 / sizeof(std::uintptr_t)]);
        finalize(model);
        return model;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return nullptr;
    }
}

bool unsafe_set_and_render_model(std::uint64_t *model,
                                 const PrismTransform *transform,
                                 std::uint64_t *render_context)
{
    if (!model || !transform || !render_context) return false;
    __try
    {
        engine.set_transform(reinterpret_cast<std::uint64_t>(model) + 0x10,
                             transform);
        const auto vtable = *reinterpret_cast<std::uintptr_t **>(model);
        if (!vtable) return false;
        const auto render = reinterpret_cast<
            void(__fastcall *)(std::uint64_t *, std::uint64_t *)>(
            vtable[0x90 / sizeof(std::uintptr_t)]);
        if (!render) return false;
        render(model, render_context);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

bool unsafe_render_independent_prediction_frames(
    std::uint64_t render_context)
{
    if (!render_context) return true;
    std::lock_guard model_lock(prediction_models_mutex);
    if (independent_frame_render_disabled.load(std::memory_order_acquire) ||
        render_fault.load(std::memory_order_acquire))
        return true;

    PredictionFrameSet frames{};
    {
        std::lock_guard lock(prediction_frames_mutex);
        if (prediction_frames.count == 0) return true;
        frames = prediction_frames;
    }

    std::size_t tractor_index = 0;
    std::size_t trailer_index = 0;
    auto *context = reinterpret_cast<std::uint64_t *>(render_context);

    for (std::size_t index = 0; index < frames.count; ++index)
    {
        const auto &frame = frames.frames[index];
        auto &models = frame.kind == reverse_assist::BodyKind::tractor
            ? tractor_prediction_models
            : trailer_prediction_models;
        auto &kind_index = frame.kind == reverse_assist::BodyKind::tractor
            ? tractor_index
            : trailer_index;
        if (kind_index >= models.size()) continue;

        if (!models[kind_index])
        {
            models[kind_index] =
                unsafe_create_render_model(frame.kind, &frame.transform);
            if (!models[kind_index]) return false;
        }
        if (!unsafe_set_and_render_model(models[kind_index],
                                         &frame.transform, context))
            return false;
        ++kind_index;
    }

    // Keep logging and file I/O out of the render callback.
    if (first_draw_pending.load(std::memory_order_relaxed) &&
        first_draw_pending.exchange(false, std::memory_order_relaxed))
        first_draw_complete.store(true, std::memory_order_release);
    return true;
}

bool unsafe_destroy_model(std::uint64_t *model)
{
    __try
    {
        std::uint64_t stored = reinterpret_cast<std::uint64_t>(model);
        std::uint64_t empty = 0;
        engine.model_transfer(&stored, &empty);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        render_fault.store(true, std::memory_order_release);
        return false;
    }
}

void suspend_prediction_rendering()
{
    independent_frame_render_disabled.store(true, std::memory_order_release);
    // Wait for the active draw. Pauses keep the pool for reuse. Only the
    // early quit callback releases native owners while the engine is live.
    std::lock_guard model_lock(prediction_models_mutex);
    std::lock_guard frame_lock(prediction_frames_mutex);
    frames_available.store(false, std::memory_order_release);
    prediction_frames = {};
}

void release_prediction_models_before_quit()
{
    suspend_prediction_rendering();
    std::unique_lock model_lock(prediction_models_mutex);
    std::size_t released = 0;
    std::size_t failed = 0;
    const auto release_pool = [&](auto &models) {
        for (auto *&model : models)
        {
            if (!model) continue;
            if (unsafe_destroy_model(model)) ++released;
            else ++failed;
            model = nullptr;
        }
    };
    release_pool(tractor_prediction_models);
    release_pool(trailer_prediction_models);
    model_lock.unlock();
    log_line("[reverse-entity] Quit cleanup: released=" + std::to_string(released) +
             " failed=" + std::to_string(failed),
             failed ? SCS_LOG_TYPE_warning : SCS_LOG_TYPE_message);
}

std::vector<reverse_assist::WheelSpec> configured_wheels(
    const VehicleConfiguration &configuration,
    const std::array<WheelTelemetry, maximum_config_wheels>
        *wheel_telemetry = nullptr)
{
    std::vector<reverse_assist::WheelSpec> result;
    const std::size_t count = configuration.wheel_count > 0
        ? std::min<std::size_t>(configuration.wheel_count,
                                maximum_config_wheels)
        : maximum_config_wheels;
    result.reserve(count);
    for (std::size_t index = 0; index < count; ++index)
    {
        const auto &wheel = configuration.wheels[index];
        if (!wheel.position_valid) continue;
        reverse_assist::WheelSpec specification{
            wheel.position.x,
            wheel.position.z,
            wheel.steerable,
            wheel.steerable_valid};
        specification.y = wheel.position.y;
        specification.radius = wheel.radius;
        specification.radius_known = wheel.radius_valid;
        if (wheel_telemetry)
        {
            const auto &runtime = (*wheel_telemetry)[index];
            // Wheel contact is the authoritative support-state signal.  The
            // lift channel is only a fallback for game/mod combinations that
            // do not publish per-wheel contact.
            if (runtime.on_ground_valid)
            {
                specification.on_ground = runtime.on_ground;
                specification.on_ground_known = true;
            }
            else if (wheel.liftable_valid && wheel.liftable &&
                     runtime.lift_valid)
            {
                specification.on_ground = runtime.lift < 0.50f;
                specification.on_ground_known = true;
            }
            if (runtime.steering_valid)
            {
                specification.steering_angle =
                    static_cast<double>(runtime.steering) *
                    2.0 * reverse_assist::pi;
                specification.steering_angle_known = true;
            }
            if (runtime.suspension_deflection_valid)
            {
                specification.suspension_deflection =
                    runtime.suspension_deflection;
                specification.suspension_deflection_known = true;
            }
        }
        result.push_back(specification);
    }
    return result;
}

template <class Geometry>
reverse_assist::WheelTopologySnapshot<Geometry>
wheel_topology_candidate(
    const VehicleConfiguration &configuration,
    const std::array<WheelTelemetry, maximum_config_wheels> &wheel_telemetry,
    const Geometry &geometry,
    const reverse_assist::GroundPlane &ground_plane)
{
    reverse_assist::WheelTopologySnapshot<Geometry> candidate{};
    candidate.geometry = geometry;
    candidate.ground_plane = ground_plane;
    const std::size_t count = configuration.wheel_count > 0
        ? std::min<std::size_t>(configuration.wheel_count,
                                maximum_config_wheels)
        : maximum_config_wheels;
    for (std::size_t index = 0; index < count && index < 64; ++index)
    {
        const auto &wheel = configuration.wheels[index];
        if (!wheel.position_valid) continue;
        const auto &runtime = wheel_telemetry[index];
        bool grounded = true;
        if (runtime.on_ground_valid)
            grounded = runtime.on_ground;
        else if (wheel.liftable_valid && wheel.liftable &&
                 runtime.lift_valid)
            grounded = runtime.lift < 0.50f;
        if (grounded)
            candidate.grounded_mask |= std::uint64_t{1} << index;
        if (wheel.liftable_valid && wheel.liftable &&
            runtime.lift_valid && runtime.lift > 0.02f &&
            runtime.lift < 0.98f)
            candidate.lift_transition_in_progress = true;
    }
    return candidate;
}

bool is_first_trailer_configuration(const char *id)
{
    return id &&
        (std::strcmp(id, SCS_TELEMETRY_CONFIG_trailer) == 0 ||
         std::strcmp(id, "trailer.0") == 0);
}

void update_vehicle_configuration(
    const scs_telemetry_configuration_t *configuration)
{
    if (!configuration || !configuration->id ||
        !configuration->attributes)
        return;

    const bool is_truck =
        std::strcmp(configuration->id,
                    SCS_TELEMETRY_CONFIG_truck) == 0;
    const bool is_trailer =
        is_first_trailer_configuration(configuration->id);
    if (!is_truck && !is_trailer) return;

    VehicleConfiguration next{};
    for (const scs_named_value_t *attribute =
             configuration->attributes;
         attribute->name; ++attribute)
    {
        if (std::strcmp(
                attribute->name,
                SCS_TELEMETRY_CONFIG_ATTRIBUTE_hook_position) == 0 &&
            attribute->value.type == SCS_VALUE_TYPE_fvector)
        {
            next.hook = attribute->value.value_fvector;
            next.hook_valid = true;
        }
        else if (std::strcmp(
                     attribute->name,
                     SCS_TELEMETRY_CONFIG_ATTRIBUTE_wheel_count) == 0 &&
                 attribute->value.type == SCS_VALUE_TYPE_u32)
        {
            next.wheel_count = std::min<scs_u32_t>(
                attribute->value.value_u32.value,
                static_cast<scs_u32_t>(maximum_config_wheels));
        }
        else if (std::strcmp(
                     attribute->name,
                     SCS_TELEMETRY_CONFIG_ATTRIBUTE_wheel_position) == 0 &&
                 attribute->value.type == SCS_VALUE_TYPE_fvector &&
                 attribute->index < maximum_config_wheels)
        {
            auto &wheel = next.wheels[attribute->index];
            wheel.position = attribute->value.value_fvector;
            wheel.position_valid = true;
            next.wheel_count = std::max<scs_u32_t>(
                next.wheel_count, attribute->index + 1);
        }
        else if (std::strcmp(
                     attribute->name,
                     SCS_TELEMETRY_CONFIG_ATTRIBUTE_wheel_steerable) == 0 &&
                 attribute->value.type == SCS_VALUE_TYPE_bool &&
                 attribute->index < maximum_config_wheels)
        {
            auto &wheel = next.wheels[attribute->index];
            wheel.steerable =
                attribute->value.value_bool.value != 0;
            wheel.steerable_valid = true;
            next.wheel_count = std::max<scs_u32_t>(
                next.wheel_count, attribute->index + 1);
        }
        else if (std::strcmp(
                     attribute->name,
                     SCS_TELEMETRY_CONFIG_ATTRIBUTE_wheel_liftable) == 0 &&
                 attribute->value.type == SCS_VALUE_TYPE_bool &&
                 attribute->index < maximum_config_wheels)
        {
            auto &wheel = next.wheels[attribute->index];
            wheel.liftable =
                attribute->value.value_bool.value != 0;
            wheel.liftable_valid = true;
            next.wheel_count = std::max<scs_u32_t>(
                next.wheel_count, attribute->index + 1);
        }
        else if (std::strcmp(
                     attribute->name,
                     SCS_TELEMETRY_CONFIG_ATTRIBUTE_wheel_radius) == 0 &&
                 attribute->value.type == SCS_VALUE_TYPE_float &&
                 attribute->index < maximum_config_wheels)
        {
            auto &wheel = next.wheels[attribute->index];
            wheel.radius = attribute->value.value_float.value;
            wheel.radius_valid = true;
            next.wheel_count = std::max<scs_u32_t>(
                next.wheel_count, attribute->index + 1);
        }
    }

    {
        std::lock_guard lock(telemetry_configuration_mutex);
        if (is_truck)
            telemetry.truck_configuration = next;
        else
            telemetry.trailer_configuration = next;
    }
}

void update_prediction_frame_targets()
{
    if (!native_ready.load(std::memory_order_acquire)) return;
    if (render_fault.load(std::memory_order_acquire))
    {
        if (!fault_reported)
        {
            fault_reported = true;
            log_line("[reverse-entity] Model creation or drawing failed. Guidance disabled for this session.",
                     SCS_LOG_TYPE_error);
        }
        return;
    }
    if (first_draw_complete.load(std::memory_order_acquire) &&
        first_draw_complete.exchange(false))
        log_line("[reverse-entity] Prediction models drawn.");
    if (!telemetry.driving || !telemetry.truck_valid || telemetry.gear >= 0)
    {
        if (frames_available.exchange(false, std::memory_order_acq_rel))
        {
            std::lock_guard lock(prediction_frames_mutex);
            prediction_frames.count = 0;
        }
        return;
    }

    static reverse_assist::StableWheelTopologyFilter<
        reverse_assist::TractorSpec> truck_topology_filter;
    static reverse_assist::StableWheelTopologyFilter<
        reverse_assist::TrailerSpec> trailer_topology_filter;
    static scs_u32_t previous_truck_wheel_count = 0;
    static scs_u32_t previous_trailer_wheel_count = 0;
    static double previous_truck_hook_x =
        std::numeric_limits<double>::quiet_NaN();
    static double previous_truck_hook_z =
        std::numeric_limits<double>::quiet_NaN();
    static double previous_trailer_hook_z =
        std::numeric_limits<double>::quiet_NaN();
    const auto now = GetTickCount64();

    const double truck_heading =
        telemetry.truck.orientation.heading * 2.0 * reverse_assist::pi;
    VehicleConfiguration truck_configuration;
    VehicleConfiguration trailer_configuration;
    std::array<WheelTelemetry, maximum_config_wheels>
        truck_wheel_telemetry{};
    std::array<WheelTelemetry, maximum_config_wheels>
        trailer_wheel_telemetry{};
    {
        std::lock_guard lock(telemetry_configuration_mutex);
        truck_configuration = telemetry.truck_configuration;
        trailer_configuration = telemetry.trailer_configuration;
        truck_wheel_telemetry = telemetry.truck_wheels;
        trailer_wheel_telemetry = telemetry.trailer_wheels;
    }
    const auto truck_wheels =
        configured_wheels(truck_configuration,
                          &truck_wheel_telemetry);
    const double truck_pitch =
        telemetry.truck.orientation.pitch * 2.0 * reverse_assist::pi;
    const double truck_roll =
        telemetry.truck.orientation.roll * 2.0 * reverse_assist::pi;
    const double truck_hook_z = truck_configuration.hook_valid
        ? static_cast<double>(truck_configuration.hook.z)
        : std::numeric_limits<double>::quiet_NaN();
    const double truck_hook_x = truck_configuration.hook_valid
        ? static_cast<double>(truck_configuration.hook.x)
        : std::numeric_limits<double>::quiet_NaN();
    const auto raw_tractor_geometry =
        reverse_assist::estimate_tractor_spec(
            truck_wheels, truck_hook_z, truck_hook_x);
    const auto raw_truck_ground_plane =
        reverse_assist::estimate_ground_plane(
            truck_wheels, truck_pitch, truck_roll);
    if (previous_truck_wheel_count != truck_configuration.wheel_count ||
        (!std::isfinite(previous_truck_hook_x) !=
             !std::isfinite(truck_hook_x)) ||
        (!std::isfinite(previous_truck_hook_z) !=
             !std::isfinite(truck_hook_z)) ||
        (std::isfinite(previous_truck_hook_x) &&
         std::abs(previous_truck_hook_x - truck_hook_x) > 0.01) ||
        (std::isfinite(previous_truck_hook_z) &&
         std::abs(previous_truck_hook_z - truck_hook_z) > 0.01))
        truck_topology_filter.reset();
    previous_truck_wheel_count = truck_configuration.wheel_count;
    previous_truck_hook_x = truck_hook_x;
    previous_truck_hook_z = truck_hook_z;
    truck_topology_filter.update(
        wheel_topology_candidate(
            truck_configuration, truck_wheel_telemetry,
            raw_tractor_geometry, raw_truck_ground_plane), now);
    const auto &stable_truck = truck_topology_filter.valid()
        ? truck_topology_filter.stable()
        : wheel_topology_candidate(
            truck_configuration, truck_wheel_telemetry,
            raw_tractor_geometry, raw_truck_ground_plane);
    const auto tractor_geometry = stable_truck.geometry;
    const auto truck_ground_plane = stable_truck.ground_plane;

    double trailer_heading = truck_heading;
    reverse_assist::GroundPlane trailer_ground_plane =
        truck_ground_plane;
    std::vector<reverse_assist::TrailerSpec> trailers;
    if (telemetry.trailer_connected && telemetry.trailer_valid)
    {
        trailer_heading =
            telemetry.trailer.orientation.heading * 2.0 *
            reverse_assist::pi;
        const double relative_heading =
            reverse_assist::normalize_angle(
                trailer_heading - truck_heading);
        const auto trailer_wheels =
            configured_wheels(trailer_configuration,
                              &trailer_wheel_telemetry);
        const double trailer_pitch =
            telemetry.trailer.orientation.pitch * 2.0 *
            reverse_assist::pi;
        const double trailer_roll =
            telemetry.trailer.orientation.roll * 2.0 *
            reverse_assist::pi;
        if (!trailer_wheels.empty() &&
            trailer_configuration.hook_valid)
        {
            const double trailer_hook_z =
                trailer_configuration.hook.z;
            const auto raw_trailer_geometry =
                reverse_assist::estimate_trailer_spec(
                    relative_heading, trailer_hook_z,
                    trailer_wheels);
            auto raw_trailer_ground_plane =
                reverse_assist::estimate_ground_plane(
                    trailer_wheels, trailer_pitch, trailer_roll);
            // A single-axle trailer cannot determine longitudinal grade from
            // its own tyre line. Reuse the tractor tyre plane for only the
            // under-constrained direction, never the suspension-tilted body.
            if (!raw_trailer_ground_plane.right_fitted)
                raw_trailer_ground_plane.slope_right =
                    truck_ground_plane.slope_right;
            if (!raw_trailer_ground_plane.rearward_fitted)
                raw_trailer_ground_plane.slope_rearward =
                    truck_ground_plane.slope_rearward;
            if (previous_trailer_wheel_count !=
                    trailer_configuration.wheel_count ||
                !std::isfinite(previous_trailer_hook_z) ||
                std::abs(previous_trailer_hook_z - trailer_hook_z) > 0.01)
                trailer_topology_filter.reset();
            previous_trailer_wheel_count =
                trailer_configuration.wheel_count;
            previous_trailer_hook_z = trailer_hook_z;
            const auto trailer_candidate = wheel_topology_candidate(
                trailer_configuration, trailer_wheel_telemetry,
                raw_trailer_geometry, raw_trailer_ground_plane);
            trailer_topology_filter.update(trailer_candidate, now);
            const auto &stable_trailer = trailer_topology_filter.valid()
                ? trailer_topology_filter.stable()
                : trailer_candidate;
            trailers.push_back(stable_trailer.geometry);
            trailer_ground_plane = stable_trailer.ground_plane;
        }
        else
        {
            trailer_topology_filter.reset();
            trailers.push_back(
                {relative_heading, 7.2, 3.0, 2.55});
        }
    }
    else
    {
        trailer_topology_filter.reset();
        previous_trailer_wheel_count = 0;
        previous_trailer_hook_z =
            std::numeric_limits<double>::quiet_NaN();
    }
    const auto prediction = reverse_assist::predict_reverse_boxes(
        telemetry.steering,
        tractor_geometry.wheelbase,
        tractor_geometry.length,
        tractor_geometry.width,
        trailers,
        tractor_geometry.rear_axle_x,
        tractor_geometry.rear_axle_z,
        tractor_geometry.center_from_rear,
        5.0, 0.05, 0.25,
        tractor_geometry.hook_from_rear,
        tractor_geometry.hook_right_from_rear,
        tractor_geometry.front_axle_steering);

    struct BodyTrack
    {
        std::vector<reverse_assist::BoundaryPoint> left;
        std::vector<reverse_assist::BoundaryPoint> right;
    };

    BodyTrack tractor_track;
    BodyTrack trailer_track;
    tractor_track.left.reserve(prediction.boxes.size());
    tractor_track.right.reserve(prediction.boxes.size());
    trailer_track.left.reserve(prediction.boxes.size());
    trailer_track.right.reserve(prediction.boxes.size());
    constexpr double envelope_clearance = 0.18;

    for (const auto &box : prediction.boxes)
    {
        if (box.kind == reverse_assist::BodyKind::trailer &&
            (trailers.empty() || box.trailer_index != 0))
            continue;

        const bool is_tractor =
            box.kind == reverse_assist::BodyKind::tractor;
        const double anchor_heading =
            is_tractor ? truck_heading : trailer_heading;
        const auto &anchor =
            is_tractor ? telemetry.truck : telemetry.trailer;
        // The predictor now starts at the configured rear axle in the
        // truck's native local coordinate system.  Keep that coordinate
        // system intact: re-anchoring each body at its telemetry placement
        // discarded the rear-bogie and short-trailer offsets that were just
        // derived from wheel and hook configuration.
        reverse_assist::GroundBox mapped_body = box;
        auto boundary =
            reverse_assist::reverse_leading_boundary(
                mapped_body, envelope_clearance);

        const auto apply_body_plane =
            [&](reverse_assist::BoundaryPoint &point) {
                const double point_world_dx =
                    point.x * std::cos(truck_heading) +
                    point.z * std::sin(truck_heading);
                const double point_world_dz =
                    -point.x * std::sin(truck_heading) +
                    point.z * std::cos(truck_heading);
                const double point_world_x =
                    telemetry.truck.position.x +
                    point_world_dx;
                const double point_world_z =
                    telemetry.truck.position.z +
                    point_world_dz;
                const double anchor_dx =
                    point_world_x - anchor.position.x;
                const double anchor_dz =
                    point_world_z - anchor.position.z;
                const double body_local_x =
                    anchor_dx * std::cos(anchor_heading) -
                    anchor_dz * std::sin(anchor_heading);
                const double body_local_z =
                    anchor_dx * std::sin(anchor_heading) +
                    anchor_dz * std::cos(anchor_heading);
                const auto &ground_plane = is_tractor
                    ? truck_ground_plane : trailer_ground_plane;
                point.y = anchor.position.y + 0.35 +
                    reverse_assist::ground_plane_height(
                        body_local_x, body_local_z, ground_plane);
            };
        apply_body_plane(boundary.left);
        apply_body_plane(boundary.right);

        // Blue tractor and orange trailer outlines always follow the two
        // reverse-leading rear corners of their own body.  They must never
        // switch to a front corner as steering or articulation increases.
        auto &track = is_tractor ? tractor_track : trailer_track;
        track.left.push_back(boundary.left);
        track.right.push_back(boundary.right);
    }

    const auto smooth_boundary = [](auto &boundary) {
            if (boundary.size() < 3) return;
            const auto original = boundary;
            for (std::size_t sample = 1;
                 sample + 1 < boundary.size(); ++sample)
            {
                boundary[sample].x =
                    original[sample - 1].x * 0.25 +
                    original[sample].x * 0.50 +
                    original[sample + 1].x * 0.25;
                boundary[sample].y =
                    original[sample - 1].y * 0.25 +
                    original[sample].y * 0.50 +
                    original[sample + 1].y * 0.25;
                boundary[sample].z =
                    original[sample - 1].z * 0.25 +
                    original[sample].z * 0.50 +
                    original[sample + 1].z * 0.25;
            }
        };
    smooth_boundary(tractor_track.left);
    smooth_boundary(tractor_track.right);
    smooth_boundary(trailer_track.left);
    smooth_boundary(trailer_track.right);

    PredictionFrameSet frames{};
    const auto publish_boundary =
        [&](const auto &boundary, reverse_assist::BodyKind kind) {
            for (std::size_t sample = 0;
                 sample + 1 < boundary.size(); ++sample)
            {
                if (frames.count >= frames.frames.size()) break;
                const auto &from = boundary[sample];
                const auto &to = boundary[sample + 1];

                const double segment_x = to.x - from.x;
                const double segment_y = to.y - from.y;
                const double segment_z = to.z - from.z;
                const double horizontal_length =
                    std::hypot(segment_x, segment_z);
                if (std::hypot(horizontal_length, segment_y) < 0.10)
                    continue;

                const double midpoint_x = (from.x + to.x) * 0.5;
                const double midpoint_y = (from.y + to.y) * 0.5;
                const double midpoint_z = (from.z + to.z) * 0.5;
                const double world_dx =
                    midpoint_x * std::cos(truck_heading) +
                    midpoint_z * std::sin(truck_heading);
                const double world_dz =
                    -midpoint_x * std::sin(truck_heading) +
                    midpoint_z * std::cos(truck_heading);
                const double local_heading =
                    std::atan2(segment_x, segment_z);
                const double elevation =
                    std::atan2(segment_y, horizontal_length);

                auto &frame = frames.frames[frames.count++];
                frame.kind = kind;
                frame.transform = make_transform(
                    telemetry.truck.position.x + world_dx,
                    midpoint_y,
                    telemetry.truck.position.z + world_dz,
                    reverse_assist::normalize_angle(
                        truck_heading + local_heading),
                    elevation);
            }
        };
    publish_boundary(tractor_track.left,
                     reverse_assist::BodyKind::tractor);
    publish_boundary(tractor_track.right,
                     reverse_assist::BodyKind::tractor);
    publish_boundary(trailer_track.left,
                     reverse_assist::BodyKind::trailer);
    publish_boundary(trailer_track.right,
                     reverse_assist::BodyKind::trailer);

    // Publish a complete snapshot. Never clear a visible frame while the next
    // one is being calculated, and never republish after suspend/quit.
    std::lock_guard lock(prediction_frames_mutex);
    if (independent_frame_render_disabled.load(std::memory_order_acquire) ||
        quit_requested.load(std::memory_order_acquire)) return;
    prediction_frames = frames;
    frames_available.store(frames.count != 0, std::memory_order_release);
}

SCSAPI_VOID channel_callback(const scs_string_t, const scs_u32_t,
                             const scs_value_t *const value, const scs_context_t context)
{
    if (!value) return;
    const auto channel_context =
        reinterpret_cast<std::uintptr_t>(context);
    switch (channel_context)
    {
    case 1:
        telemetry.gear = value->value_s32.value;
        break;
    case 2:
        telemetry.steering = value->value_float.value;
        break;
    case 3:
        telemetry.truck = value->value_dplacement;
        telemetry.truck_valid = true;
        break;
    case 4:
        telemetry.trailer_connected = value->value_bool.value != 0;
        if (!telemetry.trailer_connected)
        {
            std::lock_guard lock(telemetry_configuration_mutex);
            telemetry.trailer_wheels = {};
        }
        break;
    case 5:
        telemetry.trailer = value->value_dplacement;
        telemetry.trailer_valid = true;
        break;
    default:
        break;
    }

    const auto update_wheel =
        [channel_context, value](
            std::uintptr_t base,
            std::array<WheelTelemetry, maximum_config_wheels> &wheels,
            int field)
    {
        if (channel_context < base ||
            channel_context >= base + maximum_config_wheels)
            return false;
        const std::size_t index =
            static_cast<std::size_t>(channel_context - base);
        std::lock_guard lock(telemetry_configuration_mutex);
        auto &wheel = wheels[index];
        if (field == 0 && value->type == SCS_VALUE_TYPE_bool)
        {
            wheel.on_ground = value->value_bool.value != 0;
            wheel.on_ground_valid = true;
        }
        else if (field == 1 &&
                 value->type == SCS_VALUE_TYPE_float)
        {
            wheel.lift = value->value_float.value;
            wheel.lift_valid = true;
        }
        else if (field == 2 &&
                 value->type == SCS_VALUE_TYPE_float)
        {
            wheel.steering = value->value_float.value;
            wheel.steering_valid = true;
        }
        else if (field == 3 &&
                 value->type == SCS_VALUE_TYPE_float)
        {
            wheel.suspension_deflection = value->value_float.value;
            wheel.suspension_deflection_valid = true;
        }
        return true;
    };
    if (update_wheel(truck_wheel_on_ground_context,
                     telemetry.truck_wheels, 0) ||
        update_wheel(truck_wheel_lift_context,
                     telemetry.truck_wheels, 1) ||
        update_wheel(truck_wheel_steering_context,
                     telemetry.truck_wheels, 2) ||
        update_wheel(truck_wheel_suspension_context,
                     telemetry.truck_wheels, 3) ||
        update_wheel(trailer_wheel_on_ground_context,
                     telemetry.trailer_wheels, 0) ||
        update_wheel(trailer_wheel_lift_context,
                     telemetry.trailer_wheels, 1) ||
        update_wheel(trailer_wheel_steering_context,
                     telemetry.trailer_wheels, 2) ||
        update_wheel(trailer_wheel_suspension_context,
                     telemetry.trailer_wheels, 3))
        return;
}

SCSAPI_VOID event_callback(const scs_event_t event,
                           const void *const event_info,
                           const scs_context_t)
{
    if (quit_requested.load(std::memory_order_acquire)) return;
    if (event == SCS_TELEMETRY_EVENT_configuration)
    {
        update_vehicle_configuration(
            static_cast<const scs_telemetry_configuration_t *>(
                event_info));
    }
    else if (event == SCS_TELEMETRY_EVENT_started)
    {
        independent_frame_render_disabled.store(false,
                                                std::memory_order_release);
        telemetry.driving = true;
        telemetry.truck_valid = false;
        telemetry.trailer_valid = false;
        {
            std::lock_guard lock(telemetry_configuration_mutex);
            telemetry.truck_wheels = {};
            telemetry.trailer_wheels = {};
        }
    }
    else if (event == SCS_TELEMETRY_EVENT_paused)
    {
        suspend_prediction_rendering();
        telemetry.driving = false;
        telemetry.truck_valid = false;
        telemetry.trailer_valid = false;
        {
            std::lock_guard lock(telemetry_configuration_mutex);
            telemetry.truck_wheels = {};
            telemetry.trailer_wheels = {};
        }
    }
    else if (event == SCS_TELEMETRY_EVENT_frame_end) update_prediction_frame_targets();
}

bool register_channel(const scs_telemetry_init_params_v101_t *params, const char *name,
                      scs_value_type_t type, std::uintptr_t context)
{
    return params->register_for_channel(name, SCS_U32_NIL, type,
        SCS_TELEMETRY_CHANNEL_FLAG_each_frame | SCS_TELEMETRY_CHANNEL_FLAG_no_value,
        channel_callback, reinterpret_cast<scs_context_t>(context)) == SCS_RESULT_ok;
}

bool register_indexed_channel(
    const scs_telemetry_init_params_v101_t *params,
    const char *name,
    scs_u32_t index,
    scs_value_type_t type,
    std::uintptr_t context)
{
    return params->register_for_channel(
        name, index, type,
        SCS_TELEMETRY_CHANNEL_FLAG_each_frame |
            SCS_TELEMETRY_CHANNEL_FLAG_no_value,
        channel_callback,
        reinterpret_cast<scs_context_t>(context)) ==
        SCS_RESULT_ok;
}
}

SCSAPI_RESULT scs_telemetry_init(const scs_u32_t version,
                                 const scs_telemetry_init_params_t *const params)
{
    if (version != SCS_TELEMETRY_VERSION_1_01) return SCS_RESULT_unsupported;
    if (!params || minhook_owned) return SCS_RESULT_generic_error;
    quit_requested.store(false);
    render_fault.store(false);
    fault_reported = false;
    first_draw_pending.store(true);
    first_draw_complete.store(false);
    telemetry = {};
    const auto *api = static_cast<const scs_telemetry_init_params_v101_t *>(params);
    game_log = api->common.log;

    const auto executable = executable_path();
    if (!executable.empty())
        log_path = executable.parent_path().parent_path().parent_path() /
                   "ETS2ReverseEntityRuntime.log";
    // SCS may unload the DLL immediately on a failed initialization. Do not
    // install any hooks until every mandatory registration has succeeded.
    const bool channels =
        register_channel(api, SCS_TELEMETRY_TRUCK_CHANNEL_displayed_gear, SCS_VALUE_TYPE_s32, 1) &&
        register_channel(api, SCS_TELEMETRY_TRUCK_CHANNEL_effective_steering, SCS_VALUE_TYPE_float, 2) &&
        register_channel(api, SCS_TELEMETRY_TRUCK_CHANNEL_world_placement, SCS_VALUE_TYPE_dplacement, 3) &&
        register_channel(api, SCS_TELEMETRY_TRAILER_CHANNEL_connected, SCS_VALUE_TYPE_bool, 4) &&
        register_channel(api, SCS_TELEMETRY_TRAILER_CHANNEL_world_placement, SCS_VALUE_TYPE_dplacement, 5);

    if (!channels)
    {
        log_line("[reverse-entity] Required telemetry unavailable. No hooks installed.", SCS_LOG_TYPE_error);
        return SCS_RESULT_generic_error;
    }
    std::size_t wheel_channels = 0;
    for (scs_u32_t index = 0;
         index < static_cast<scs_u32_t>(maximum_config_wheels);
         ++index)
    {
        wheel_channels += register_indexed_channel(
            api, SCS_TELEMETRY_TRUCK_CHANNEL_wheel_on_ground,
            index, SCS_VALUE_TYPE_bool,
            truck_wheel_on_ground_context + index);
        wheel_channels += register_indexed_channel(
            api, SCS_TELEMETRY_TRUCK_CHANNEL_wheel_lift,
            index, SCS_VALUE_TYPE_float,
            truck_wheel_lift_context + index);
        wheel_channels += register_indexed_channel(
            api, SCS_TELEMETRY_TRUCK_CHANNEL_wheel_steering,
            index, SCS_VALUE_TYPE_float,
            truck_wheel_steering_context + index);
        wheel_channels += register_indexed_channel(
            api, SCS_TELEMETRY_TRUCK_CHANNEL_wheel_susp_deflection,
            index, SCS_VALUE_TYPE_float,
            truck_wheel_suspension_context + index);
        wheel_channels += register_indexed_channel(
            api, SCS_TELEMETRY_TRAILER_CHANNEL_wheel_on_ground,
            index, SCS_VALUE_TYPE_bool,
            trailer_wheel_on_ground_context + index);
        wheel_channels += register_indexed_channel(
            api, SCS_TELEMETRY_TRAILER_CHANNEL_wheel_lift,
            index, SCS_VALUE_TYPE_float,
            trailer_wheel_lift_context + index);
        wheel_channels += register_indexed_channel(
            api, SCS_TELEMETRY_TRAILER_CHANNEL_wheel_steering,
            index, SCS_VALUE_TYPE_float,
            trailer_wheel_steering_context + index);
        wheel_channels += register_indexed_channel(
            api, SCS_TELEMETRY_TRAILER_CHANNEL_wheel_susp_deflection,
            index, SCS_VALUE_TYPE_float,
            trailer_wheel_suspension_context + index);
    }
    log_line("[reverse-entity] Per-wheel telemetry channels registered: " +
             std::to_string(wheel_channels));
    const bool events =
        api->register_for_event(SCS_TELEMETRY_EVENT_frame_end, event_callback, nullptr) == SCS_RESULT_ok &&
        api->register_for_event(SCS_TELEMETRY_EVENT_started, event_callback, nullptr) == SCS_RESULT_ok &&
        api->register_for_event(SCS_TELEMETRY_EVENT_paused, event_callback, nullptr) == SCS_RESULT_ok &&
        api->register_for_event(SCS_TELEMETRY_EVENT_configuration, event_callback, nullptr) == SCS_RESULT_ok;

    if (!events)
    {
        log_line("[reverse-entity] Event registration failed. No hooks installed.", SCS_LOG_TYPE_error);
        return SCS_RESULT_generic_error;
    }
    if (initialize_engine(executable) && !install_native_hooks())
        log_line("[reverse-entity] Native backend unavailable. Telemetry only.", SCS_LOG_TYPE_warning);
    return SCS_RESULT_ok;
}

SCSAPI_VOID scs_telemetry_shutdown(void)
{
    quit_requested.store(true, std::memory_order_release);
    suspend_prediction_rendering();
    if (remove_native_hooks())
        log_line("[reverse-entity] Telemetry shutdown completed.");
    game_log = nullptr;
}
