# Building from source

The native entity build targets ETS2 1.62.4.2 Steam Windows x64 via the exact executable profile in `src/entity_runtime/build_profiles.hpp`.

## Requirements

- Visual Studio 2026 with Desktop development with C++ and the v145 toolset.
- SCS SDK telemetry headers in `third_party/scs-sdk-plugin/scs_sdk/include`.
- MinHook source files and headers in `third_party/minhook-1.3.4` (only MinHook is used; ReShade itself is not linked or loaded).
- PowerShell 7 for packaging. SCS Conversion Tools 2.21 are only needed when regenerating models. The converted resources are included.

## Components

1. Build `src/entity_runtime/ETS2ReverseEntityRuntime.vcxproj` as `Release|x64`.
2. Build and run `src/entity_runtime/BuildProfileTests.vcxproj` as `Release|x64`.
   To also verify the installed executable without starting ETS2, pass its full path and uppercase SHA-256 digest as the two arguments to BuildProfileTests.exe. Build and run the Release x64 target in src/world_runtime/KinematicsTests.vcxproj for offline prediction checks.
3. Run tools/PackageRelease.ps1 from PowerShell 7. It builds the .scs, Full, Runtime_for_Workshop and Workshop_Content archives, with file and package checksums. Keep the project folder name ETS2_Reverse_Posture_Assistant for the licensing profile.
4. For a model change only, tools/GenerateEntityModels.ps1 creates the two guide sources. Reconvert and synchronize material paths with the tools/PackageMod.ps1 allowlist. Do not add old dashboard overrides or accessory definitions.
5. Test installer scripts in an isolated Windows directory. A separate game session is needed to evaluate line visibility and shutdown. No publishing is performed by these scripts.

The runtime checks the executable SHA-256 and verifies two hook signatures (vehicle rendering and quit handling) and four helper signatures before installing native hooks. A mismatch leaves the plug-in in telemetry-only mode.

The MinHook v1.3.4 source archive comes from https://codeload.github.com/TsudaKageyu/minhook/zip/refs/tags/v1.3.4
with SHA-256 172708123daa0c98d20d3a980b16a50be14af243dc95dee6f79c24193ad010e4.
Build from the extracted source directory. No additional runtime DLL is needed.

## Local build identity

Use a short unpack path and the same VS v145 toolchain and Windows SDK for comparisons. Rebuild Release x64 before packaging. The project uses /Brepro and MaxSpeed with debug information and whole-program optimization disabled. Compare the DLL digest with FILE_HASHES.txt. Archive timestamps may vary. Rebuilding with a different compiler or SDK can change the output hash.
