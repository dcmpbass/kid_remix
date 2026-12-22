# Contributing to kid_remix

This repository holds a native Linux port of Killer Is Dead built from the
player's own disc, plus matched decompiled C that replaces translated
functions. Outside developers are welcome to work on the port, and to take
it over or co-maintain it.

## Build from source

Follow the README: build the v1.07 ReXGlue SDK with the
[Jammy recipe](common/BUILD-JAMMY-v1.08.md), then run
`bash kid_remix/installer/install_v1_18.sh --iso ./owned.iso --sdk SDK --overrides-dir ./decomp --output NEW_DIR`.
The installer verifies the disc, generates the title code locally, builds it
with Clang 21 and LLD 20.1.8, and writes a launcher. The default override directory is `decomp/`. Keep generated code,
game files and built executables out of commits and issues.

## Where things live

- `decomp/` holds the matched decompiled C. `kid_overrides_v1_13.cpp` has
  20,555 integer functions and `kid_overrides_float_v1_09.cpp` has 1,715
  floating-point functions (22,270 in total). Each function is an
  `extern "C" void sub_XXXXXXXX(PPCContext& ctx, uint8_t* base)` definition
  preceded by a `// Guest address 0x...` comment.
- Next to each `.cpp`, the `.json` inventory lists the addresses. The
  `kid-*-names-v1.02.json` sidecars map each address to a name, `fn_<address>` until
  a name is proven. `manifest-*.json`, `override-sha256-*.txt` and
  `PROVENANCE-*.txt` record counts, validation and hashes.
  `decomp/LICENSE` applies to everything in `decomp/`.
- `kid_remix/source-template-v1.04/recomp/` is the host source (entry point, CMake project and title
  configuration). `common/` and `kid_remix/installer/` hold the installer,
  launcher and checks. These are MIT licensed.

## How override rounds land

The matching decompilation runs separately. Functions are matched against the
original code and checked against the translated code they replace. Each
release round then has to pass a full gameplay run. A round that passes is
published as a new versioned override set in `decomp/`. The installer is
bumped to pin the new hashes, and CHANGELOG.md records the counts. Files in
`decomp/` are replaced on every round, so report problems in them as issues
rather than editing them in a pull request.

## Report issues

Open a GitHub issue with:

- the installer command you ran;
- the output of `--verify-only`;
- your distribution, CPU, GPU and driver;
- the `launch.sh --print-command` output;
- the relevant lines from `local-install/state/logs/`.

Do not attach disc images, game files or built executables.

## Propose taking over

Open an issue titled "Maintainer proposal". Describe what you want to own,
such as the Linux port, another platform, packaging or enhancements, and
how you would keep the release rules. Those rules are:

- the player supplies the disc;
- no game data or prebuilt game executables ship;
- `decomp/` keeps its own license terms.

Override rounds will keep arriving in `decomp/` whoever maintains the port.
