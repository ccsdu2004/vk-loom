# 17. Loom ABI Policy

> Status: proposed. Loom is pre-1.0 and currently does **not** promise a stable
> ABI. This document defines the surface and gates we will use to make an ABI
> promise at 1.0.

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

- `abi_contract` compile-time layout checks are part of CTest (`policy` label).
- Every public-header change must run Debug and Release builds.
- Before a release, compare the exported symbol list of the previous and new
  binaries and attach the diff to the release notes.
- An old consumer binary built against the previous release must load and run
  against the new DLL for the ABI smoke test.
- `doc_check --frozen` must pass for any documentation change.

## 5. Versioning and deprecation

- `MAJOR`: ABI-breaking change.
- `MINOR`: ABI-compatible additions and behaviour changes.
- `PATCH`: ABI-compatible fixes only.

Deprecations are announced for at least one minor release before removal.
Removing a deprecated function is a major change.

## 6. Current gaps

- The exported-symbol comparison and old-consumer smoke test are manual and
  still need CI automation.
- `loom-ui` is intentionally excluded while its widget surface is under review.
- The support matrix must be re-validated when the MSVC toolset changes.

## 7. Change process

An ABI-breaking change requires an ADR that records the reason, the migration
path, the affected symbols, and the version bump. Update the layout baseline in
`test/abi/AbiContract.cpp` in the same commit as the ABI change.
