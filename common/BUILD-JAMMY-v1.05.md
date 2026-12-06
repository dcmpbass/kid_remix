# Jammy release build prerequisites v1.05

Build the full ReXGlue SDK and locally generated titles with Clang 21 and
LLD 20.1.8. The SDK's C++23 code uses `std::format` and `std::expected`.
Use the LLVM 21.1.8 C++ runtimes built against the pinned Jammy sysroot.
Build everything that shares the SDK C++ ABI with the same libc++ headers.

From the release source bundle, fetch and assemble the listed Jammy
packages. Set `REXGLUE_LLD` to the absolute path of LLD 20.1.8. Use the
exact LLVM monorepo source release 21.1.8. These commands assume a shell
starting at the kit root and new writable output paths.

```bash
bash sysroot-jammy/fetch_debs_v1_01.sh ./jammy-debs
bash sysroot-jammy/assemble_sysroot_v1_00.sh ./jammy-debs ./jammy-root
export JAMMY_SYSROOT="$PWD/jammy-root"
export SDK_TOOLCHAIN_FILE="$PWD/cmake/toolchain-jammy-x86-64-v2_v1_04.cmake"
export REMIX_TOOLCHAIN_FILE="$PWD/cmake/toolchain-jammy-x86-64-v2_v1_03.cmake"
export SDK_JOBS=2 REMIX_JOBS=2
bash common/build_llvm_runtimes_v1_00.sh ./llvm-project-21.1.8.src ./llvm-build ./llvm-prefix
export JAMMY_LIBCXX_PREFIX="$PWD/llvm-prefix"
export JAMMY_LIBCXX_LICENSE="$JAMMY_LIBCXX_PREFIX/LLVM-RUNTIMES-LICENSE-v1.00.txt"
export SDK_WORK_DIR="$PWD/sdk-build"
bash common/bootstrap_sdk_v1_08.sh ./sdk-release-jammy-v1.06
```

The SDK v1.06 ABI manifest retains the original SDK toolchain digest. The
v1.04 toolchain above has the same CMake settings. Its comment history and
filename changed, so a local build records the new filename and digest.
The v1.08 bootstrap resolves `CC` and `CXX` to absolute paths before
configuring the SDK. The title installer defaults to the v1.03 toolchain.

Check the owned image against the [supported disc catalog](SUPPORTED-DISCS-v1.02.json).
Follow the kit's [README](../README.md) to verify the image and install. The
SDK build includes the separate code generation tool and headers. The
kit is assembled with the runtime libraries from that SDK. Use the
matching SDK and build configuration for the local installation.

Use the exact SDK base, patches, sources and build inputs recorded in
`common/sdk-source-manifest-v1.02.json`. The owner-reviewed corresponding
source materials accompany the runtime candidate. The full development SDK
is built separately and provides the local code-generation executable.
