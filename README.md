# Fallout 4 High-Poly Dismemberment Fix

Unified CommonLibF4 release based on [asdasdduck's PR #1](https://github.com/LZB7/Fallout-4-High-Poly-Dismemberment-Fix/pull/1) with [srchnfnd's empty-row fix and OG observations](https://github.com/LZB7/Fallout-4-High-Poly-Dismemberment-Fix/issues/2). Original LZB7 code remains open-source software licensed under MIT. Combined binaries carry additional GPL obligations. See [distribution terms](docs/LICENSING.md).

A small Windows x64 F4SE plugin that corrects truncated mesh-range starts in Fallout 4's dismemberment compute pipeline. Meshes still need valid segments, cut offsets and SSF definitions. The plugin does not edit assets, split meshes, reorder triangles or redistribute Bethesda shaders.

## Compatibility

| Fallout 4 | Minimum matching F4SE | 1.2.0 main | 1.2.2-experimental | Evidence |
|---|---|---|---|---|
| OG 1.10.163 | 0.6.23 | Enabled | Enabled | Decoded image tested. srchnfnd saw a clean sleeve and cap on modified PR code |
| NG 1.10.980 | 0.7.1 | Disabled | Live checks only | No NG execution or gameplay evidence |
| NG 1.10.984 | 0.7.2 | Disabled | Live checks only | No NG execution or gameplay evidence |
| AE 1.11.221 | 0.7.8 | Enabled | Enabled | Reference EXE and Address Library tested, no gameplay claim |
| AE 1.11.240 | 0.7.9 | Enabled | Enabled | Maintainer gameplay-tested unified 1.2.0 and both standalone maintenance builds |

**1.2.0** is the approved main release. **1.2.2-experimental** is for [NG community testing](docs/Nexus-Experimental.txt). It can decline installation or fall back to native behavior. Crashes remain possible. A loader match alone does not establish compatibility. See [live checks and provenance](docs/NG.md). The independent OG comparison covered the contributor port with the empty-row correction. Thanks to srchnfnd for identifying [issue #2](https://github.com/LZB7/Fallout-4-High-Poly-Dismemberment-Fix/issues/2), supplying the outfit data and proposing the correction.

Install the matching F4SE and Address Library for F4SE Plugins, plus the x64 Visual C++ runtime. Follow [installation and logging instructions](docs/Nexus-Primary.txt). Only one copy of the DLL should be installed. The [historical standalone branch](https://github.com/LZB7/Fallout-4-High-Poly-Dismemberment-Fix/tree/legacy/ae-1.11.240) remains available under MIT without these new plugin dependencies.

## Build and verify

Windows x64, VS 2022 C++ Build Tools with Windows SDK, Python 3, Git, PowerShell and xmake 3.1.2. Use a short path. Open PowerShell in a short parent directory. Put xmake and Python on PATH or pass -Python with the Python executable path. For an extracted corresponding source ZIP, skip Git setup and run both Build.ps1 commands from the extracted root.

```powershell
git clone --recursive https://github.com/LZB7/Fallout-4-High-Poly-Dismemberment-Fix.git HPDF
cd HPDF
# For an existing checkout run git submodule update --init --recursive instead.
./Build.ps1 -Variant primary
./Build.ps1 -Variant experimental
```

The wrapper verifies pinned checkouts and DLL metadata. Automatic installation is disabled. Outputs stay in build/primary and build/experimental. For full testing supply `-RunTests -ReferenceOG <decoded-163-memory-image> -Reference221 <221-exe> -ReferenceAE <240-exe> -AddressLibrary <bin-folder> -FixtureDirectory <private-replay-folder>`. Keep the six private fixtures (native.dxbc, indices.bin, vertices.bin, arm-constants.bin, thigh-constants.bin, right-thigh-constants.bin) out of source distributions. Tests exercise mapped images, rollback, mock dispatch and D3D11 WARP. WARP uses a known program and cannot establish any runtime's live shader identity.

For packaging from a clean Git checkout, run `python scripts/package.py --destination dist --spdlog <spdlog-v1.16.0.zip>` with `--experimental` for 1.2.2-experimental. Use the original upstream ZIP whose digest is in dependencies.json. Keep each binary with its source. Use the recursive Git checkout for development. The source snapshot includes the checked out trees, their hash inventory and the exact spdlog input. Extract to a short path and run Build.ps1. The xmake package manager may need network access.

## Developer map

| Files | Responsibility |
|---|---|
| src/Plugin.cpp, src/commonlibf4-plugin.cpp.in | F4SE metadata, loader gates, Address Library resolution, verified three-site install and rollback |
| src/RuntimeProfiles.h, src/Sites.h | Per-build evidence and shared instruction, target and layout checks |
| src/Runtime.cpp, src/Runtime.h | Synchronous scope, native forwarding, D3D11 selection and bounded logging |
| src/Correction.h, src/ShaderTransform.h | Packed range plan and complete-program validation before restoring high start bits |
| src/ShaderResources.h, src/BindingTelemetry.h | View windows, buffer capacity, alias and device checks |
| tests/SiteTests.cpp, tests/ProductionHarness.cpp, tests/TestHooks.cpp | Private mapped references, negative mutations and real trampoline with synthetic callbacks |
| tests/CorrectionTests.cpp, tests/ShaderReplay.h, tests/ShaderIdentityTests.cpp | Empty rows, output comparisons and malformed shader rejection |

## Implementation

The engine packs range starts into the high 16 bits of constant records. The fix preserves the original records and supplies two additional start bits per record in unused constant space. Five integer instructions restore each 18-bit start before the stock shader computes its range end. It does not widen triangle counts or generated vertex IDs. Unsupported ranges retain native processing and are not reported as fixed.

Only three synchronous interception points remain: per-shape scope, constant upload and the compute Run tail. Native asynchronous geometry ownership is unchanged; no observer job map, post/readback hook, actor reference tracking, GPU wait, geometry copy or global D3D interception is introduced. The stack-only resource descriptor snapshot remains part of safety validation, with no descriptor serialization. Minimal messages go through a small asynchronous queue, with repeated default fallback messages suppressed.

`src/RuntimeProfiles.h` selects immutable addresses, exact code hashes, image size, helper identity, TLS/renderer globals, caller guard and F4SE minimum before patching. Both AE profiles retain conservative startup contracts, including downstream layout/output assumptions. There is no blanket address delta or unsupported-runtime override. All three hooks install transactionally with original-call/branch verification; the tail remains E9. The module and shared-pool trampoline wrapper remain pinned for process lifetime.

Both builds recognize the exact validated shader hash and accept checksum-valid containers whose complete executable and input/output signature chunks reconstruct to that exact program; only known non-executable metadata chunks may differ. This is stronger than matching a shader family, reflection interface or a short opcode pattern. Different executable instructions are not accepted without a separately investigated transformation. Pool/view bounds, raw alignment, output alias rejection, immediate-context/device checks and per-dispatch COM ownership are unchanged.

## Project status and licensing

The experimental build flag includes live NG admission and optional verbose evidence. To add a runtime, establish its exact sites, helper and allocation windows and minimum loader. Keep exact image profiles in enabledProfiles and conditional profiles in live(). Synchronize src/commonlibf4-plugin.cpp.in and the verifier and cover acceptance and rejection with reference, mutation and loader tests. Promote it by moving the reviewed profile and metadata to the shared set. No INI override exists.

The fix supports up to 12 records, 18-bit aligned start indices and 16-bit triangle counts within the original buffer. It cannot repair missing segmentation, wrong shape-to-SSF matches or invalid cut data. No replacement SSF is required by the plugin.

See [licensing and attribution](docs/LICENSING.md), [contribution guidance](CONTRIBUTING.md), [issue reporting](SUPPORT.md) and [future work](docs/FUTURE.md). The project's original code is MIT-licensed.
