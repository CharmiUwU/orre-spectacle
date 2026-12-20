# Sources and verification

The installer retrieves source tools and package dependencies on the first build. Game inputs, converted data and the generated XD repository stay on the player's Mac. Keep input JSON, caches and build directories outside a public checkout.

## Upstream revisions

[tools/common.py](../tools/common.py) records and checks the following revisions. The game edition uses Orre's Game source settings to build the generated repository locally.

| Project | Commit | Role |
|---|---|---|
| [Orre Launcher](https://github.com/chasem-dev/orre-launcher) | `98673953f381d5bf8d90f70690c7859244904a2f` | Orre pack parsers and converters. [MIT notice](../tools/stock/ORRE-LICENSE) |
| [XD port](https://git.softwareauralabs.com/chase/pokemon-colosseum.git) | `d15748a07d0208da94130954c825be93e7b5d83f` | Local base for the gameplay changes |
| [XD decompilation](https://github.com/chasem-dev/Pokemon-XD-Decomp) | `919b71308ac76bf788b5ad8b67c8f7830793eaf1` | Orre's XD build. The pinned source contains a CC0 1.0 notice |
| [ooz](https://github.com/powzix/ooz) | `05038060aa68f9187ae9923b2388ca8db40e58d1` | Local compression reader. See the GPL-3.0-or-later notice in `kraken.cpp` |
| [sse2neon](https://github.com/DLTcollab/sse2neon) | `2272251cc3ad9cba8b8c47c4065811cfb396b802` | Apple silicon conversion. See the upstream MIT license |
| [bcdec](https://github.com/iOrange/bcdec) | `80859ed3b7afb1c527a2a99d70c61457bea72d0c` | Texture decoding. See the upstream dual license |

The [Sword audio builder](../builders/max-audio/build.py) uses [wwiser](https://github.com/bnnm/wwiser) at `9412b38be555cc16c37e455f8393539de4013548`. Install [vgmstream-cli](https://github.com/vgmstream/vgmstream) and [FFmpeg](https://ffmpeg.org/) separately. Additional references and dependencies include [StarsMmd's GameCube model tools](https://github.com/StarsMmd/Blender-Addon-Gamecube-Models), [SPICA](https://github.com/gdkchan/SPICA), [EffectLibrary](https://github.com/KillzXGaming/EffectLibrary) and [Pokémon Showdown data via @pkmn/dex](https://github.com/pkmn/ps). See the [npm lockfile](../builders/later-tables/package-lock.json).

The five README images are development captures. Installer ZIPs have their own instructions and contain text files only. Their source lists and archive checks are in [release](../release). No ROM, converted model, music track, texture collection, prebuilt launcher or private game checkout is included.

## Check a source checkout

Use the Python environment in the [game setup guide](GAME.md#build). Run these commands in the repository root. Choose a new directory for the archive build. No game files are needed for this step.

```sh
python3 -I -B -m unittest discover -s tests -p 'test*.py'
python3 -I -B spectacle.py plan --packs all
python3 -I -B release/preview.py ../release-check
python3 -I -B release/preview.py --check ../release-check
```

The release builder uses explicit file lists. It checks the 25 ZIPs, paths, file permissions, presets and inner checksums. Use `shasum -a 256 -c SHA256SUMS` in a complete download folder. For a single kit compare the digest of the ZIP with its row and then check the extracted files using the inner manifest.

## Check a local game build

Build the complete edition into `../Spectacle` as described in the [install guide](GAME.md). The first three checks work without launching a game. Use the last command only when a local Battle Bond music file was supplied.

```sh
python3 -I -B spectacle.py verify ../Spectacle
python3 -I -B tests/check_effects.py ../Spectacle
python3 -I -B tests/check_audio.py ../Spectacle/mods/effects/moves-fx-13.bin
python3 -I -B tests/check_bond.py ../Spectacle
```

The Z-Move check covers 52 attack variants, 34 dances, 114 visual records and 88 audio keys. The full library also checks 583 particle entries, 584 placements, 1,021 images, 610 camera timelines, 108 meshes, 582 model keys and 1,230 audio entries. Z-only builds use a smaller bank. Local decoder differences can change individual sound samples slightly.

### Launcher and playback

- [Source selection](../tests/check_source.cjs) loads the launcher's own modules to select the generated game repository, clear the overrides and resolve the original release again. Run `node tests/check_source.cjs ../orre-launcher ../Spectacle` with a local launcher source checkout.
- [Picker checks](../tests/check_shows.py) exercise show and venue routing, including incomplete selections. With a local XD checkout and `--appkit` they also exercise the hidden menu. These tests stub battle choices.
- [Battle replays](../tests/check_battle.py) use compiled game objects from a separate Apple silicon test checkout and replace only the opening menu object with a selector. They run offscreen with a temporary home folder, cards disabled and audio directed to a local WAV. Use `--check-full` with the complete edition to check each show’s featured effects against the playback log. Across test runs all 59 shows finished and all 52 Z-Move variants and 52 Max move keys played. These shows sample 57 regular animation keys. The remaining regular animations have bank checks only. The 5,723 picker combinations have routing coverage. Playing every show in every arena is outside that test.
- [Battle Bond mix](../tests/check_bond_mix.py) checks the recorded mix against a supplied theme during three exhibitions. The [mixer test](../tests/check_bond.c) also checks the loop, duplicate requests, two owners, mute and release on switch, faint and battle end.

Verification used the Orre 0.7.0 and 0.7.1 launcher code and the 0.7.1 native build script on Apple silicon with locally available compiler dependencies. Interactive setup and live speaker output have not been certified by these checks.
