# 17. Loom ABI Policy

> Status: adopted via `adr/ADR-028-abi-stability-policy.md`. Loom is pre-1.0 and
> currently does **not** promise a stable ABI. This document defines the surface
> and gates we will use to make an ABI promise at 1.0.

## 1. Published ABI scope

The published ABI currently covers the core `loom` library and the published
helper libraries listed in the README (`loom-geometry`, `loom-text`,
`loom-input`, and other installed, non-experimental targets).

The following are explicitly **out of scope** until a separate decision says
otherwise:

- `loom-ui`
- `loom-world`
- `loom-field` (design-only)
- samples, tests, golden images, and internal headers under `src/private`

## 2. Support matrix

An ABI guarantee is only meaningful for a fixed binary toolchain. The initial
target matrix is:

| Item | Supported baseline |
|---|---|
| OS | Windows 10/11 x64 |
| Compiler | MSVC 2022 (VS 17.x) |
| C++ standard | C++20 |
| Runtime | MSVC dynamic runtime (`/MD`, `/MDd`) |
| Vulkan | Vulkan SDK used by the build |

Changing compiler major version, STL implementation, runtime mode, or
architecture is treated as a potential ABI break until explicitly tested.

## 3. ABI rules

1. Public value types keep a frozen size and alignment. The baseline lives in
   `test/abi/AbiContract.cpp` and is checked at compile time.
2. Public classes with non-trivial state use pimpl/opaque handles. Adding a
   data member to an exported class is an ABI break.
3. STL containers, `std::function`, and template instantiations must not be
   exposed as inline data members at the ABI boundary. They may appear in
   function signatures only when both sides are built by the same toolchain.
4. Exported symbols are deliberate. No internal helper, template body, or
   implementation detail should become a required import.
5. Behaviour changes that do not change layout are API/behaviour changes, not
   ABI breaks, but still follow semantic versioning and release notes.

## 4. Verification gates

- `abi_contract_layout` freezes published value-type layouts in CTest.
- `abi_toolchain_matrix` pins the supported compiler/toolset/architecture/C++
  standard baseline and fails on drift.
- `abi_exports*` hashes the core and published helper DLL export lists
  (Debug and Release baselines) and fails on unreviewed symbol changes.
- `abi_symbol_regression` verifies every symbol in
  `test/abi/required_symbols_loom.txt` (the frozen published core exports) is
  still exported. Additions are allowed; removing or renaming a required symbol
  fails, so an older consumer keeps linking even after a hash baseline update.
- `abi_consumer_smoke` compiles, links, and runs a minimal external consumer
  that exercises a representative slice of the ABI (value types and exported
  free functions) headlessly.
- Every public-header change must run Debug and Release builds.
- `doc_check --frozen` must pass for any documentation change.

## 5. Versioning and deprecation

- `MAJOR`: ABI-breaking change.
- `MINOR`: ABI-compatible additions and behaviour changes.
- `PATCH`: ABI-compatible fixes only.

Deprecations are announced for at least one minor release before removal.
Removing a deprecated function is a major change.

## 6. Current gaps

- `loom-ui` / `loom-world` are intentionally excluded while their surfaces are
  under review.
- The support matrix must be re-validated when the MSVC toolset changes.

## 7. Change process

The overall policy — published scope, support matrix, semantic versioning, and
deprecation — is codified in `adr/ADR-028-abi-stability-policy.md`. An
ABI-breaking change requires an ADR that records the reason, the migration
path, the affected symbols, and the version bump. Update the layout baseline in
`test/abi/AbiContract.cpp` in the same commit as the ABI change.

## 8. Intentional `detail` exports

The core DLL deliberately exports a set of `loom::detail::*` symbols. These are
not accidental leaks; they are required by two in-tree patterns:

1. **Header-only templates across helper DLLs.** `OwnedResource<T>` /
   `ResourceView<T>` and `mesh_data::from*` are header templates instantiated in
   helper libraries. Their out-of-line helpers — `detail::LifetimeHandle`,
   `detail::acquireLifetimeHandle`, `detail::retireLifetimeHandle`,
   `detail::computeBoundsFromVertices` — must be exported so helper DLLs can
   link.
2. **White-box contract tests.** `test/` links the core DLL and inspects internal
   state through `detail::rendererWaitIdle`,
   `detail::rendererGpuDrivenBackend`, `detail::ResourceFactory::*`,
   `detail::validationIssueCount`, and similar.

Because these live in the `detail` namespace, they are **not** part of the
published ABI promise even though they appear in the export table. The
`abi_exports` gate hashes the full export set, so any added, removed, or renamed
`detail` symbol forces a deliberate baseline review. New `detail` exports are
discouraged unless required by one of the two patterns above; prefer keeping
such helpers inside `src/` or behind the header templates that already need
them.

## 9. Public-header audit

The exported class surface was audited against the pimpl / opaque-handle rule in
§3.2 and ADR-019:

- **pimpl / opaque (compliant).** `Renderer`, `RenderGraph`, `Material`, `Mesh`,
  `Window`, `DeletionQueue`, and `ExternalSemaphore` hide all state behind
  `std::unique_ptr<Impl>`; `EscapeHatch` exposes only opaque `void*` handles.
- **Per-frame contexts (compliant).** `FrameContext` and `PassBuilder` hold
  non-owning internal state pointers (`detail::FrameContextState*`,
  `detail::PassBuilderState*`) and are valid only within a frame.
- **Value types (allowed).** `MaterialDesc`, `MeshData`, `RenderItem`,
  `VertexLayout`, `SubpassDesc`, `GpuPassTiming`, and the `*Desc` structs carry
  STL members by design; §3.3 permits this because both sides are built by the
  same toolchain.
- **Resolved (pimpl).** `BufferView`, `QueryPool`, and `RecordedCommands` were
  converted to pimpl (opaque `Impl` in `src/resource/ResourceWrappers.cpp`,
  out-of-line constructor/destructor/accessors). No STL member is now exposed at
  the ABI boundary.

Note: `__declspec(dllexport)` on these classes already exported their inline
members, so the `abi_exports` symbol set is unchanged; only the class layout
changed. These three classes are not part of the frozen value-type layout set in
`test/abi/AbiContract.cpp`, and under the pre-1.0 policy the layout change is
accepted. Freezing their new pimpl size there is a possible follow-up.
