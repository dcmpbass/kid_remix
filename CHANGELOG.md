# Changelog

## v0.5.0

- New: `install.sh` installs the game with one command. It downloads a ready build kit (107 MB), so you need no compiler and need not build the SDK. The long way with the build guide still works.
- Updated the matched override set to 20,555 integer and 1,715 floating-point functions (22,270 total, 454 more than v0.4.0), with updated address maps and installer checksums.
- The production override set passed gameplay validation.
- The mouse pointer now hides when the mouse has not moved for two seconds. Before, it stayed in the picture all the time. Move the mouse or click to bring it back. `launch.sh --ui.cursor_timeout=0` keeps it visible.
- Replaced the LLVM libunwind library that comes with this package with a corrected build of the same version. The old one could abort a game while it was closing. We saw that in Captain America: Super Soldier, but not in this game.
- Added a note about the use of AI to the README.
- v0.4.0 and all older versions could not be installed by following the build guide. Two files that the guide needs were not in the package. The installer refused an SDK that was built with the guide. On 22 December 2026, 42 of the 247 Ubuntu packages were also gone from the address in the download script.
- This is fixed. The two files are in the package, the installer accepts an SDK built with the guide, and the Ubuntu packages come from a fixed snapshot that keeps them. We built the SDK with the guide and installed the game with it, on one PC with Ubuntu 26.04. That gave exactly our own game program.
- Rewrote the build guide and the install section of the README. They now say which tools to install first, where every file comes from, and how much disk space and time it takes.
- Corrected references to files that are not in the package, for example in LICENSE.
- Ultrawide and 60 fps retain their reserved launcher entry. The launcher now also knows the option `--fps` and says that it is not available for this game. Before, the game started and ignored it.

## v0.4.0

- Updated the override set to 20,150 integer and 1,666 floating-point functions (21,816 total), with new address maps and updated installer checksums.
- Reserved a launcher entry for ultrawide. Ultrawide and 60 fps are still being tested and are not offered in this release.
- Added the launcher option `--print-command`.
- Added CONTRIBUTING.md and a maintainers section to the README.

## v0.3.0

- Added the recomp.fyi project listing in `.recomp.json`.

## v0.2.0

- Added opt-in performance and quality graphics presets to the local launcher.
- Updated the matched override set to 17,973 integer and 1,480 floating-point functions.
- Added guest-address name maps and license terms under `decomp/`.
