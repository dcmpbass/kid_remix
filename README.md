# Killer Is Dead Remix

Build a local Linux x86-64 port from your owned retail base disc. The target
is Ubuntu 22.04 Jammy (glibc 2.35) on x86-64-v2.

## Bring your own disc

Use the image SHA-256 and edition in
[SUPPORTED-DISCS](common/SUPPORTED-DISCS-v1.02.json). The installer also checks
the root XEX against the [title descriptor](kid_remix/installer/supported-disc-v1.00.json).
Use `--disc-dir DIR` for an extracted disc. Remove any title updates or
patches from the input. With `--iso`, keep the image in a directory free
of update sidecars. The installer refuses a mismatched base executable.

## Build and install

Build the full v1.06 ReXGlue development SDK using the matching
[Jammy recipe](common/BUILD-JAMMY-v1.05.md) and its corresponding-source
build materials. Use Clang 21, LLD 20.1.8, CMake, Ninja and Python 3.
Use the same sysroot and LLVM runtimes. The installer defaults to the
[Jammy title toolchain](cmake/toolchain-jammy-x86-64-v2_v1_03.cmake).
Set `CXX` to a Clang 21 executable name or path to override `clang++-21`.

```bash
bash kid_remix/installer/install_v1_13.sh --iso ./owned.iso --verify-only
bash kid_remix/installer/install_v1_13.sh --iso ./owned.iso \
  --sdk ./sdk-release-jammy-v1.06 --overrides-dir ./decomp \
  --output ./local-install
./local-install/launch.sh
```

## Settings

Place launcher options before any game options.

```bash
./local-install/launch.sh --preset original
./local-install/launch.sh --preset performance
./local-install/launch.sh --preset quality
```

`original` is the default and uses the runtime settings you already use.
`performance` selects 1x rendering and 4x anisotropic filtering.
`quality` selects 2x rendering and 16x anisotropic filtering. Both opt-in
presets enable VSync. The runtime’s 2x Vulkan scaling is experimental.
The presets leave the guest frame cap in place.

The opt-in presets load a versioned TOML from `local-install/presets/`.
If you use a custom TOML, merge the preset’s `[gpu]` keys into it and
launch with the `original` preset and your existing `--config_file` flag.
`--print-command` shows the full command without starting the game.

## Ultrawide and 60 fps

Ultrawide and 60 fps are still being tested for this title and are not
offered in this release. The launcher keeps a reserved entry for them, and
`--wide 21:9` or `--wide 32:9` reports that the mode is not available.

## Maintainers / contributors wanted

The native port in this repository is open for an outside developer to take
over or co-maintain. The matching decompilation continues in the background,
and its verified functions keep arriving here as new override sets in
`decomp/`. Progress and the project claim are tracked in the [killerisdead_remix](https://github.com/dcmpbass/killerisdead_remix) repository.
See [CONTRIBUTING](CONTRIBUTING.md) for how to build, where the decompiled C
lives, how override rounds land and how to propose taking over.

## Legal and credits

The game is generated and compiled locally from the owned disc. See
[LICENSE](LICENSE) and [NOTICE](NOTICE) for permissions and credits.
See [decomp/LICENSE](decomp/LICENSE) for the override terms.
This independent project is unaffiliated with the original rights holders.
