# Contributing

Enforce the same complete-program shader identity checks in both builds. Runtime metadata is an allowlist, not proof of compatibility. New profiles need clean-executable provenance, verified calling conventions/private offsets, exact signatures, correct relative branch targets, helper identities, TLS and renderer references, loader minima and shader evidence. Validate the complete profile before installing any hooks. Do not relax a failing safety predicate to force activation.

Run CPU, private mapped-PE hook, resource/device and GPU replay tests appropriate to changes. Preserve stock instructions and full output equivalence for representable operations. Generated counts alone are insufficient evidence; compare complete output buffers. Report static, host, GPU replay and gameplay evidence separately. Do not commit game executables, native/modified Bethesda shader bytecode, meshes, fixture buffers, large captures or personal paths.

For new runtimes supply a matching Address Library and decoded reference privately, add mutation tests for new contracts and check Query, Load and the generated metadata. Do not infer NG support from AE. Review docs/LICENSING.md before adding linked code.
