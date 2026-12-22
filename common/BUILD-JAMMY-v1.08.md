# SDK build guide v1.08

The game is built with the ReXGlue SDK. The package has no finished SDK. You
build it here once, from public sources.

If you only want to play, you do not need this guide. `install.sh` in the
package installs the game with one command.

**Work in the unpacked release archive.** The repository alone does not hold
all the build files. Use one `bash` terminal for all steps, and start in the
folder that holds `SHA256SUMS`. If a command stops with an error, do not go on
with the next one.

## What you need

- A 64-bit Intel or AMD PC with Ubuntu 22.04 or newer. Step 1 needs `sudo`.
- About 6 GB of free disk space for the SDK: 3.5 GB for the build and 2.2 GB
  for LLD, the linker. The [README](../README.md) says how much the game needs.
- An internet connection. The steps download about 3.5 GB.
- Time. On one fast PC steps 2 and 3 took about 17 minutes, with the downloads.
  The server with the Ubuntu packages is slow at times, so it can take longer.
- A folder whose full path has only letters, digits and `. _ / + @ -`. A space
  in the path stops the build.

We built the SDK and the games on Ubuntu 26.04. On 22.04 and 24.04 we ran all
steps, but compiled nothing: we put in our finished files instead. Other
systems were not tested.

## 1. Install the tools

Ubuntu 26.04:

```bash
sudo apt update
sudo apt install clang-21 llvm-21 cmake ninja-build python3 curl git patch pkg-config xz-utils
sudo apt install libx11-6 libx11-xcb1 libwayland-client0 libvulkan1
```

The second line is for the SDK's code generator and for the game, which use
these libraries.

Ubuntu 22.04 and 24.04 have no Clang 21. The LLVM project offers it on its own
package server, [apt.llvm.org](https://apt.llvm.org/):

```bash
sudo apt update
sudo apt install cmake ninja-build python3 curl git patch pkg-config xz-utils
sudo curl -fsSL -o /etc/apt/trusted.gpg.d/apt.llvm.org.asc https://apt.llvm.org/llvm-snapshot.gpg.key
. /etc/os-release
echo "deb https://apt.llvm.org/$VERSION_CODENAME/ llvm-toolchain-$VERSION_CODENAME-21 main" | sudo tee /etc/apt/sources.list.d/llvm-21.list
sudo apt update
sudo apt install clang-21 llvm-21
sudo apt install libx11-6 libx11-xcb1 libwayland-client0 libvulkan1
```

Only for Ubuntu 22.04: the SDK needs CMake 3.25 or newer, and 22.04 has 3.22.
These lines put CMake 4.2.3 from the [CMake project](https://cmake.org/download/)
into the current folder:

```bash
curl -fLO --retry 3 https://github.com/Kitware/CMake/releases/download/v4.2.3/cmake-4.2.3-linux-x86_64.tar.gz
echo "5bb505d5e0cca0480a330f7f27ccf52c2b8b5214c5bba97df08899f5ef650c23  cmake-4.2.3-linux-x86_64.tar.gz" | sha256sum --check
tar xzf cmake-4.2.3-linux-x86_64.tar.gz
export PATH="$PWD/cmake-4.2.3-linux-x86_64/bin:$PATH"
```

## 2. Get the LLVM source and LLD 20.1.8

Both files come from the release pages of the LLVM project:
[21.1.8](https://github.com/llvm/llvm-project/releases/tag/llvmorg-21.1.8) and
[20.1.8](https://github.com/llvm/llvm-project/releases/tag/llvmorg-20.1.8). The
first one (159 MB) is also attached to our release, with the same checksum. The
second one has 2 GB, because LLVM offers LLD only as a part of that archive.

```bash
curl -fLO --retry 3 https://github.com/llvm/llvm-project/releases/download/llvmorg-21.1.8/llvm-project-21.1.8.src.tar.xz
curl -fLO --retry 3 https://github.com/llvm/llvm-project/releases/download/llvmorg-20.1.8/LLVM-20.1.8-Linux-X64.tar.xz
sha256sum --check <<'SUMS'
4633a23617fa31a3ea51242586ea7fb1da7140e426bd62fc164261fe036aa142  llvm-project-21.1.8.src.tar.xz
1ead36b3dfcb774b57be530df42bec70ab2d239fbce9889447c7a29a4ddc1ae6  LLVM-20.1.8-Linux-X64.tar.xz
SUMS
```

Both lines must end with `OK`. If one does not, delete that file and download
it again. Then unpack the parts that are needed:

```bash
tar xJf llvm-project-21.1.8.src.tar.xz llvm-project-21.1.8.src/{cmake,runtimes,libcxx,libcxxabi,libunwind,libc,llvm/cmake,llvm/utils}
mkdir -p lld-20.1.8
tar xJf LLVM-20.1.8-Linux-X64.tar.xz -C lld-20.1.8 --strip-components=1 --occurrence=1 LLVM-20.1.8-Linux-X64/bin/lld
```

You can delete `LLVM-20.1.8-Linux-X64.tar.xz` now.

Do not use the package `lld-20` of Ubuntu or apt.llvm.org. It calls itself
"Ubuntu LLD 20.1.8", and our build files refuse that name.

## 3. Build the SDK

`REXGLUE_LLD` must be the absolute path of LLD 20.1.8. The script named here
starts the LLD from step 2 with libraries from `jammy-root`, because newer
Ubuntu versions no longer have one of the libraries it needs.

```bash
bash sysroot-jammy/fetch_debs_v1_02.sh ./jammy-debs
bash sysroot-jammy/assemble_sysroot_v1_00.sh ./jammy-debs ./jammy-root
export JAMMY_SYSROOT="$PWD/jammy-root"
export REXGLUE_LLD="$PWD/tools/lld-wrapper-v1.00/ld.lld"
export SDK_TOOLCHAIN_FILE="$PWD/cmake/toolchain-jammy-x86-64-v2_v1_04.cmake"
export REMIX_TOOLCHAIN_FILE="$PWD/cmake/toolchain-jammy-x86-64-v2_v1_03.cmake"
export SDK_JOBS=2 REMIX_JOBS=2
bash common/build_llvm_runtimes_v1_02.sh ./llvm-project-21.1.8.src ./llvm-build ./llvm-prefix
export JAMMY_LIBCXX_PREFIX="$PWD/llvm-prefix"
export JAMMY_LIBCXX_LICENSE="$JAMMY_LIBCXX_PREFIX/LLVM-RUNTIMES-LICENSE-v1.00.txt"
export SDK_WORK_DIR="$PWD/sdk-build"
bash common/bootstrap_sdk_v1_08.sh ./sdk-release-jammy-v1.07
```

The SDK is then in `sdk-release-jammy-v1.07`. Go on with step 3 of the
[README](../README.md).

If the first line stops, for example because the connection was lost, run it
again. It keeps the packages it already has. The other scripts refuse to write
into folders that exist. To repeat one of them, first delete the folders it
made:

| Script | Folders |
|---|---|
| `assemble_sysroot_v1_00.sh` | `jammy-root` |
| `build_llvm_runtimes_v1_02.sh` | `llvm-build`, `llvm-build-source`, `llvm-prefix` |
| `bootstrap_sdk_v1_08.sh` | `sdk-build`, `sdk-release-jammy-v1.07` |

## In a new terminal

The game installer needs some of these settings. If you closed the terminal
after step 3, go back to the folder and run this first. On Ubuntu 22.04 also
repeat the `export PATH` line from step 1.

```bash
export JAMMY_SYSROOT="$PWD/jammy-root"
export JAMMY_LIBCXX_PREFIX="$PWD/llvm-prefix"
export REXGLUE_LLD="$PWD/tools/lld-wrapper-v1.00/ld.lld"
```

## Details

- **Compilers.** The SDK and the game are built with Clang 21 and LLD 20.1.8.
  The SDK's C++23 code uses `std::format` and `std::expected`. Everything that
  shares the SDK's C++ ABI is built with the same libc++ headers, those of the
  LLVM 21.1.8 runtimes from step 3. `CC` and `CXX` can name another Clang 21.
- **Ubuntu packages.** They come from `snapshot.ubuntu.com`, state of
  2026-12-05. Every file is checked against the size and SHA-256 in
  `sysroot-jammy/fetch_list_v1_00.tsv`.
- **Change to LLVM.** The runtime script changes one function of libunwind
  before it builds the libraries. The change is in
  `common/llvm-patches-v1.00/libunwind-signal-row-v1.00.patch`. The LLVM source
  folder stays as it is. SDK v1.07 differs from v1.06 only in
  `lib/libunwind.so.1`.
- **ABI manifest.** Our own SDK v1.07 was built with an older copy of the v1.04
  toolchain file, in which only the comments differ. A local build therefore
  records another file name and checksum. The installer accepts this one
  difference from the archived runtime. It refuses any other difference in the
  ABI manifest.
- **Toolchain files.** The SDK uses v1.04. The game installer uses v1.03 by
  itself.
- **Sources.** `common/sdk-source-manifest-v1.05.json` records the exact SDK
  commit, patches, source archives and build files.
- **Discs.** The [supported disc catalog](SUPPORTED-DISCS-v1.02.json) lists the
  accepted images.
