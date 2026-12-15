#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace reverse_assist::compatibility
{
enum class HookId
{
    command_dispatch,
    vehicle_render_dispatch,
};

enum class EngineHelperId
{
    model_transfer,
    model_parameter_init,
    model_load,
    set_transform,
};

struct HookSpec
{
    HookId id;
    std::string_view name;
    std::uintptr_t rva;
    std::array<std::uint8_t, 16> signature;
};

struct EngineHelperSpec
{
    EngineHelperId id;
    std::string_view name;
    std::uintptr_t rva;
    std::array<std::uint8_t, 16> signature;
    std::size_t signature_size;
};

struct BuildProfile
{
    std::string_view id;
    std::string_view game_version;
    std::string_view executable_sha256;
    std::array<HookSpec, 2> enabled_hooks;
    std::array<EngineHelperSpec, 4> engine_helpers;
};

// ETS2 1.62.4.2 Steam x64, revision 25ba9cb527ff.
constexpr std::array ets2_162_4_2_engine_helpers{
    EngineHelperSpec{EngineHelperId::model_transfer, "model_transfer",
                     0x00346150,
                     {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x74,
                      0x24, 0x10, 0x57, 0x48, 0x83, 0xec, 0x20, 0x48},
                     16},
    EngineHelperSpec{EngineHelperId::model_parameter_init,
                     "model_parameter_init", 0x00426cb0,
                     {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x6c,
                      0x24, 0x18, 0x56, 0x57, 0x41, 0x56, 0x48, 0x83},
                     16},
    EngineHelperSpec{EngineHelperId::model_load, "model_load", 0x01610aa0,
                     {0x40, 0x53, 0x56, 0x41, 0x56, 0x48, 0x83, 0xec,
                      0x40, 0x80, 0xbc, 0x24, 0x80, 0x00, 0x00, 0x00},
                     16},
    EngineHelperSpec{EngineHelperId::set_transform, "set_transform",
                     0x01404170,
                     {0x48, 0x89, 0x5c, 0x24, 0x08, 0x57, 0x48, 0x83,
                      0xec, 0x40, 0x48, 0x8b, 0xd9, 0x48, 0x8b, 0xfa},
                     16},
};

constexpr BuildProfile current_build{
    "ets2-1.62.4.2-steam-public-25ba9cb527ff",
    "1.62.4.2",
    "A94F930A4321EC4F1E984E4550B72667AF50E8AE0A0CB9057C22DFA69755C485",
    std::array{
        HookSpec{HookId::command_dispatch, "command_dispatch", 0x001e7ea0,
                 {0x40, 0x53, 0x48, 0x81, 0xec, 0x40, 0x0c, 0x00,
                  0x00, 0x48, 0x8b, 0xd9, 0x83, 0xfa, 0xff, 0x0f}},
        HookSpec{HookId::vehicle_render_dispatch,
                 "vehicle_render_dispatch", 0x007844b0,
                 {0x48, 0x89, 0x74, 0x24, 0x20, 0x57, 0x48, 0x83,
                  0xec, 0x20, 0x48, 0x8b, 0x42, 0x18, 0x48, 0x8b}},
    },
    ets2_162_4_2_engine_helpers,
};

template <typename SignatureReader>
bool enabled_hook_signatures_match(const BuildProfile &profile,
                                   SignatureReader &&reader,
                                   std::size_t *failed_index = nullptr)
{
    for (std::size_t index = 0; index < profile.enabled_hooks.size(); ++index)
    {
        const auto &hook = profile.enabled_hooks[index];
        if (!reader(hook.rva, hook.signature.data(), hook.signature.size()))
        {
            if (failed_index) *failed_index = index;
            return false;
        }
    }
    return true;
}

template <typename SignatureReader>
const BuildProfile *select_build_profile(std::string_view executable_sha256,
                                         SignatureReader &&reader,
                                         bool *exact_hash_match = nullptr,
                                         std::size_t *failed_index = nullptr)
{
    if (exact_hash_match) *exact_hash_match = false;
    if (executable_sha256 != current_build.executable_sha256 ||
        !enabled_hook_signatures_match(current_build, reader, failed_index))
        return nullptr;
    if (exact_hash_match) *exact_hash_match = true;
    return &current_build;
}

constexpr const HookSpec *find_hook(const BuildProfile &profile, HookId id)
{
    for (const auto &hook : profile.enabled_hooks)
        if (hook.id == id) return &hook;
    return nullptr;
}

template <typename SignatureReader>
bool engine_helper_signatures_match(const BuildProfile &profile,
                                    SignatureReader &&reader,
                                    std::size_t *failed_index = nullptr)
{
    for (std::size_t index = 0; index < profile.engine_helpers.size(); ++index)
    {
        const auto &helper = profile.engine_helpers[index];
        if (helper.rva == 0 || helper.signature_size == 0 ||
            helper.signature_size > helper.signature.size() ||
            !reader(helper.rva, helper.signature.data(), helper.signature_size))
        {
            if (failed_index) *failed_index = index;
            return false;
        }
    }
    return true;
}

constexpr const EngineHelperSpec *find_engine_helper(const BuildProfile &profile,
                                                      EngineHelperId id)
{
    for (const auto &helper : profile.engine_helpers)
        if (helper.id == id) return &helper;
    return nullptr;
}
}
