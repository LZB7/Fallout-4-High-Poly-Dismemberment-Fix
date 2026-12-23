# Fallout 4 High-Poly Dismemberment Fix

Local integration candidate based on [asdasdduck’s PR #1](https://github.com/LZB7/Fallout-4-High-Poly-Dismemberment-Fix/pull/1) with [srchnfnd’s empty-row fix and OG observations](https://github.com/LZB7/Fallout-4-High-Poly-Dismemberment-Fix/issues/2). Original LZB7 code remains open-source software licensed under MIT. Combined binaries carry additional GPL obligations. See [distribution terms](docs/LICENSING.md).

A small Windows x64 F4SE plugin that corrects truncated mesh-range starts in Fallout 4's dismemberment compute pipeline. Meshes still need valid segments, cut offsets and SSF definitions. The plugin does not edit assets, split meshes, reorder triangles or redistribute Bethesda shaders.

| Candidate runtime | Minimum F4SE | Evidence |
|---|---|---|
| 1.11.240 | 0.7.9 | Production gameplay baseline. Port tested on mapped image only |
| 1.11.221 | 0.7.8 | Experimental, exact executable and Address Library checked |
| 1.10.163 | 0.6.23 | Experimental, decoded image checked. srchnfnd reported a clean sleeve and cap on modified PR code with the correction enabled, wireframe fragments disabled |

Other versions including NG are rejected. No gameplay claim applies to these local DLLs. Both builds use these three profiles. Primary 1.1.0 requires exact DXBC identity. Experimental 1.1.1 allows only the equivalent containers described below. Use one DLL at a time.

## Build and verify

Windows x64, VS 2022 C++ Build Tools with Windows SDK, Python 3, Git, PowerShell and xmake 3.1.2. Use a short path. Run from the repository root.

```powershell
git submodule update --init --recursive
./Build.ps1 -Variant primary
./Build.ps1 -Variant experimental
```

The wrapper verifies pinned checkouts and DLL metadata. Automatic installation is disabled. Outputs stay in build/primary and build/experimental. For full testing supply -RunTests -ReferenceOG <decoded-163-memory-image> -Reference221 <221-exe> -ReferenceAE <240-exe> -AddressLibrary <bin-folder> -FixtureDirectory <private-replay-folder>. Keep the six private fixtures (native.dxbc, indices.bin, vertices.bin, arm-constants.bin, thigh-constants.bin, right-thigh-constants.bin) out of source distributions. Tests exercise mapped images, rollback, mock dispatch and D3D11 WARP. WARP uses a known program and cannot establish any runtime’s live shader identity.

For local review run python scripts/package.py --destination dist --spdlog <spdlog-v1.16.0.zip> with --experimental for 1.1.1. Keep each binary with its source. Use the recursive Git checkout for development. The source snapshot includes the checked out trees, their hash inventory and the exact spdlog input. Extract to a short path and run Build.ps1. The xmake package manager may need network access.

## Implementation

The engine packs range starts into the high 16 bits of constant records. The fix preserves the original records and supplies two additional start bits per record in unused constant space. Five integer instructions restore each 18-bit start before the stock shader computes its range end. It does not widen triangle counts or generated vertex IDs. Unsupported ranges retain native processing and are not reported as fixed.

Only three synchronous interception points remain: per-shape scope, constant upload and the compute Run tail. Native asynchronous geometry ownership is unchanged; no observer job map, post/readback hook, actor reference tracking, GPU wait, geometry copy or global D3D interception is introduced. The stack-only resource descriptor snapshot remains part of safety validation, with no descriptor serialization. Minimal messages go through a small asynchronous queue, with repeated default fallback messages suppressed.

`src/RuntimeProfiles.h` selects immutable addresses, exact code hashes, image size, helper identity, TLS/renderer globals, caller guard and F4SE minimum before patching. Both AE profiles retain conservative startup contracts, including downstream layout/output assumptions. There is no blanket address delta or unsupported-runtime override. All three hooks install transactionally with original-call/branch verification; the tail remains E9. The module and shared-pool trampoline wrapper remain pinned for process lifetime.

The primary configuration recognizes the exact validated shader hash. Experimental builds additionally accept checksum-valid containers whose complete executable and input/output signature chunks reconstruct to that exact program; only known non-executable metadata chunks may differ. This is stronger than matching a shader family, reflection interface or a short opcode pattern. Different executable instructions are not accepted without a separately investigated transformation. Pool/view bounds, raw alignment, output alias rejection, immediate-context/device checks and per-dispatch COM ownership are unchanged.

## Project status and licensing

The original diagnostic/corrective development project is preserved outside this maintained source tree. No new gameplay verification on 221 is claimed.

See [licensing and attribution](docs/LICENSING.md), [contribution guidance](CONTRIBUTING.md), [issue reporting](SUPPORT.md) and [future work](docs/FUTURE.md). The project's original code is MIT-licensed.
