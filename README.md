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

## Install with one command

This is the easy way. You need no compiler and no administrator rights.

- **System:** 64-bit Linux with glibc 2.35 or newer, and a graphics card with a
  Vulkan driver. We tried the installer up to the build in small test systems
  with Ubuntu 22.04, 24.04 and 26.04, Debian 12 and 13, Fedora, Arch and the
  packages of SteamOS 3.7 and 3.10. We have not tried it on a Steam Deck.
- **Disc:** an image of your own disc, see above.
- **Free space:** 12 GB. On one fast PC it took 11 minutes.

Download `kid_remix-linux-x86_64-….tar.gz` from the
[releases](https://github.com/dcmpbass/kid_remix/releases) into an empty folder
and open a terminal there.

```bash
tar xzf kid_remix-linux-x86_64-*.tar.gz
cd kid_remix-linux-x86_64-*/
bash install.sh "/path/to/your/disc.iso"
./local-install/launch.sh
```

`install.sh` checks your PC and the disc. Then it downloads the
[build kit](https://github.com/dcmpbass/remix-build-kit) (107 MB), checks it and
builds the game from your disc. If a system package is missing, it stops and
shows the command that installs it. If the download is cut off, run the same
command again, and it goes on.

- `--output FOLDER` chooses another new folder for the game. An existing folder
  is never changed.
- `--jobs N` sets how many files are compiled at the same time. Without it, the
  number fits your processor and memory.
- `--check-only` does everything except the build.
- The kit stays in `~/.local/share/remix-build-kit` (0.6 GB). The finished game
  does not need it. To remove it: `rm -r ~/.local/share/remix-build-kit`

## Build and install

This is the long way, without the build kit. You build the SDK and the game on
your own PC. The package has no finished SDK and no game files.

- **System:** Ubuntu 22.04 or newer on a 64-bit Intel or AMD PC, and a graphics
  card with a Vulkan driver. We built the game on Ubuntu 26.04. The
  [build guide](common/BUILD-JAMMY-v1.08.md) says what we checked on 22.04 and
  24.04.
- **Disk:** about 21 GB of free space, with a copy of your disc image.
- **Time:** on one fast PC the SDK took 17 minutes and the game 12 minutes.

**1. Unpack the release archive.** Download
`kid_remix-linux-x86_64-….tar.gz` from the
[releases](https://github.com/dcmpbass/kid_remix/releases) into an empty
folder and open a terminal there. The repository alone does not hold all the
build files.

```bash
tar xzf kid_remix-linux-x86_64-*.tar.gz
cd kid_remix-linux-x86_64-*/
```

**2. Build the SDK** with the [build guide](common/BUILD-JAMMY-v1.08.md). It
starts with the tools you have to install. Stay in the same terminal
afterwards.

**3. Add your disc image** under the name `owned.iso`. It must be a real file.
The installer refuses a symbolic link.

```bash
cp "/path/to/your/disc.iso" owned.iso
```

**4. Check the image, install the game and start it.**

```bash
bash kid_remix/installer/install_v1_18.sh --iso ./owned.iso --verify-only
bash kid_remix/installer/install_v1_18.sh --iso ./owned.iso \
  --sdk ./sdk-release-jammy-v1.07 --overrides-dir ./decomp \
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

## Mouse pointer

The mouse pointer hides when the mouse has not moved for two seconds. Move
the mouse or click to bring it back. To keep it visible all the time:

```bash
./local-install/launch.sh --ui.cursor_timeout=0
```

Another number changes the seconds. Give this option at every start. A
`cursor_timeout` in your own config file has no effect, because the launcher
always sets a value.

## Ultrawide and 60 fps

Ultrawide and 60 fps are still being tested for this title and are not
offered in this release. The launcher keeps a reserved entry for them.
`--wide 21:9`, `--wide 32:9` and `--fps` report that the mode is not available
and do not start the game.

## Maintainers / contributors wanted

The native port in this repository is open for an outside developer to take
over or co-maintain. The matching decompilation continues in the background,
and its verified functions keep arriving here as new override sets in
`decomp/`. Progress and the project claim are tracked in the [killerisdead_remix](https://github.com/dcmpbass/killerisdead_remix) repository.
See [CONTRIBUTING](CONTRIBUTING.md) for how to build, where the decompiled C
lives, how override rounds land and how to propose taking over.

## Use of AI

Most of the decompiled C in `decomp/` was written by AI models. Most of the
rest is library code that was matched automatically. The port, the tools and
these documents were also written with AI models. Decompiled functions were
checked automatically against the original machine code before they were
accepted. Not every function has been read by a person.

## Legal and credits

The game is generated and compiled locally from the owned disc. See
[LICENSE](LICENSE) and [NOTICE](NOTICE) for permissions and credits.
See [decomp/LICENSE](decomp/LICENSE) for the override terms.
This independent project is unaffiliated with the original rights holders.
