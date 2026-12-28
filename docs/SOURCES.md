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

The launcher screenshots and individual battle frames come from the fresh installation test. The picker preview is an offscreen capture of the native menu. The development images in the exhibition guide show earlier builds. Installer ZIPs have their own instructions and contain text files only. Their source lists and archive checks are in [release](../release). No ROM, converted model, music track, texture collection, prebuilt launcher or private game checkout is included.

## Where each part comes from

`spectacle.py` puts the packs together from private stages. [tools/stages.py](../tools/stages.py) lists them in order, with the games each one reads. A stage is built once for your games and the revision of its converter, then used again.

| Part | Read from |
|---|---|
| Pokémon models, shiny colours and motions | The newest of Legends Z-A, Scarlet, Legends Arceus, Sword and Ultra Sun that has the look |
| Battle data of the added species and forms | The first edition's roster: Battle Revolution, Ultra Sun and the Switch games, and Pokémon Showdown data |
| Gigantamax models | Sword's update |
| Portraits, box pictures, icons | Drawn from the converted models |
| Closed eyes, Substitute, the cloud above a giant | Scarlet and Legends Z-A, Scarlet, Sword |
| Move scripts, particles, props, places, cameras, screen effects | Sword, Scarlet, Legends Z-A and Ultra Sun |
| Move sounds | The sound banks of the same games |
| Z-Moves, trainer dances, Mega Evolution, Battle Bond, item icons | Ultra Sun, with XD's and Battle Revolution's own trainers |
| The rush at the target and which motion goes with which move | Legends Z-A, Scarlet and Sword |
| Trainers of Pokémon Masters EX | Your PMX models. Their motions come from XD's trainers, Ultra Sun's Z-Move dances and Sword's Dynamax throw, fingers and mouths from the trainers of Ultra Sun and Sword |
| Tables the game is compiled with: actors' tracks, camera keys, double battles, attack motions, effect programs | The same scripts and programs. They are written on your Mac and stay there |
| Venues | Battle Revolution, Ultra Sun, Sword, Scarlet and Legends Z-A |

The repository holds the converters, choices such as which script plays for which move, and measurements such as the frame at which a blow lands. It holds no meshes, pictures, sounds, texts, curves or programs from a game.

## Check a source checkout

Use the Python environment in the [game setup guide](GAME.md#build). Run these commands in the repository root. Choose a new directory for the archive build. No game files are needed for this step.

```sh
python3 -I -B -m unittest discover -s tests -p 'test*.py'
python3 -I -B spectacle.py plan --packs all
python3 -I -B release/preview.py ../release-check
python3 -I -B release/preview.py --check ../release-check
```

The release builder uses explicit file lists. It checks the 26 ZIPs, paths, file permissions, presets and inner checksums. Use `shasum -a 256 -c SHA256SUMS` in a complete download folder. For a single kit compare the digest of the ZIP with its row and then check the extracted files using the inner manifest.

## Check a local game build

Build the complete edition into `../Spectacle` as described in the [install guide](GAME.md). The first three checks work without launching a game. Use the last command only when a local Battle Bond music file was supplied.

```sh
python3 -I -B spectacle.py verify ../Spectacle
python3 -I -B tests/check_effects.py ../Spectacle
python3 -I -B tests/check_audio.py ../Spectacle/mods/effects/moves-fx-15.bin
python3 -I -B tests/check_bond.py ../Spectacle
```

The effect check covers 52 Z-Move variants, 34 dances, 169 visual records and 88 Z sounds, 985 effects with 1,059 images, 986 placements, 853 camera timelines, 207 models and 983 model keys, 907 move rows and 2,126 sounds.

### Launcher and playback

- [Source selection](../tests/check_source.cjs) loads the launcher's own modules to select the generated game repository, clear the overrides and resolve the original release again. Run `node tests/check_source.cjs ../orre-launcher ../Spectacle` with a local launcher source checkout.
- [Picker checks](../tests/check_shows.py) exercise show and venue routing, including incomplete selections. With a local XD checkout and `--appkit` they also exercise the hidden menu. These tests stub battle choices.
- [Battle replays](../tests/check_battle.py) use compiled game objects from a separate Apple silicon test checkout and replace only the opening menu object with a selector. They run offscreen with a temporary home folder, cards disabled and audio directed to a local WAV. Use `--check-full` with the complete edition to check each show’s featured effects against the playback log. Across test runs all 59 shows finished and all 52 Z-Move variants and 52 Max move keys played. These shows sample 57 regular animation keys. The remaining regular animations have bank checks only. The 5,723 picker combinations have routing coverage. Playing every show in every arena is outside that test.
- [Battle Bond mix](../tests/check_bond_mix.py) checks the recorded mix against a supplied theme during three exhibitions. The [mixer test](../tests/check_bond.c) also checks the loop, duplicate requests, two owners, mute and release on switch, faint and battle end.

## Tests of 11n

We used an Apple M4 Max with 128 GB of memory running macOS 27.3.1, and the modules and build scripts of the signed [Orre Launcher 0.7.1 Mac release](https://github.com/chasem-dev/orre-launcher/releases/tag/v0.7.1). We started them from Terminal. The launcher's own window was last used with 11g, see below.

| Check | Observed result |
|---|---|
| Downloads | All 26 ZIPs match `SHA256SUMS` and all 11,322 inner checksums passed. Every preset produced the expected plan. |
| Clean gameplay build | Everything was converted from an empty cache in several sittings, with four to six conversions at once on a Mac that was busy with other work, about five hours altogether. The long first steps ran with the source as it was a few hours earlier; their converters did not change after that. A part of the attack motions was made in a second work folder. The last steps and both editions were built from the final ZIP, extracted into an empty folder. All 1,464 files verified. The edition without trainers has 1,222 files and passed the same checks. The Python environment and the downloaded source tools were those of an earlier test. |
| Against the edition we play | The result was compared with the private build of 11n that has been running since 27 December. The models, shiny colours and motions of all 1,522 looks, the attack pictures, attack models, Z-Moves, Mega Evolution and the files of the 38 trainers are the same. Four things differ: small pictures of 48 looks, the rounding of some sounds, a softer picture of the campaign’s trainer on the result screen, and Zeraora and Cyclizar, who shut their eyes when they sleep only here. |
| Trainers of Pokémon Masters EX | The 38 trainers of the default list all have a model and a portrait. 37 blink and 35 move their lips. The 59 exhibition battles showed 37 of them, two different ones each time. The last one, Larry, got a battle of his own through a changed list. We looked at trainers during a Z-Move, a Dynamax entrance and a double battle. A list changed during a battle took effect with the next one. All 1,009 were converted with this code and measured for arms, capes and skirts that jump. We looked at more than a hundred of them. |
| Custom source | Orre’s own scripts accepted the local repository, checked it out and compiled an arm64 XD from an empty compile cache in about 3 minutes. With the fields cleared they went back to the original release. |
| Exhibitions | All 59 shows ran to their end offscreen, each with all effects it is listed for. **Play XD** started the campaign with its own card folder. |
| Picker | All 5,723 pairs of shows and venues passed the routing test. The hidden menu passed its checks with 59 shows, 97 previews and all three buttons. The edition without trainers passed the same tests. |
| Effects, sounds and Battle Bond | The effect banks, 2,126 sounds and the Battle Bond mixer passed their checks. In the recorded mix the theme started with each of three transformations and stopped on switch, faint and battle end. |
| Pokédex and texture kits | Their converters have not changed since 11g. The Ash-Greninja kit and the ZIP with all three texture sets were converted again from these ZIPs. The models and the 22,580 pictures equal our packs of 11g. |

Not tested: other Macs and macOS versions, a whole campaign, every show in every venue, and 11n in the launcher's own window.

## Tests of the earlier editions

These results belong to 11g Preview 2. A fresh build exposed stale checksums in Preview 1. Docstring edits had changed the source bytes of two stadium readers. Older caches contained the finished rooms, which hid the mismatch. Preview 2 updates 13 reader revisions used by venues 92–99 and 103–113. The room checksums stayed the same. Both the release builder and its audit now reconstruct and compile all 55 converter profiles without a room cache. The new test rejected the original public ZIP on venue 92 and passed on the replacement.

We used an Apple M4 Max running macOS 27.2.1 and the signed [Orre Launcher 0.7.1 Mac release](https://github.com/chasem-dev/orre-launcher/releases/tag/v0.7.1). The launcher app itself is named Colosseum Launcher. We verified its archive against the release digest, checked the app signature and opened it with separate test profiles, home folders and cards. We used Orre’s normal controls with speaker output disabled. The campaign and automated battle tests used offscreen Metal rendering.

| Check | Observed result |
|---|---|
| [Release downloads](https://github.com/CharmiUwU/orre-spectacle/releases/tag/11g-preview.2) | All 25 ZIPs matched the public manifest. All 4,455 internal checksums passed. Every preset produced the expected plan. The 14 stock archives were byte-identical between releases. |
| First run | Orre downloaded its setup tools and HD textures, accepted the US disc images and built XD release `2026.12.11.xd1`. One profile had only XD, the other had Colosseum and XD. |
| Standalone Ash-Greninja | The Pokédex went from 386 to 387, displayed its animated model and the game loaded the new entry. |
| Full Pokédex | Orre read and compiled 514 entries from eight packs with no reported pack errors. The UI showed 900 Pokémon. XD loaded 1,028 models and reached its title screen. |
| HD collections | The three individual builds and combined kit produced matching hashes for 22,580 PNGs. Orre indexed 22,429 unique replacements after duplicate names and engine exclusions. |
| Removing stock packs | Moving the eight model folders and three texture folders out restored 386 entries. XD started again with Orre’s own textures. |
| Clean gameplay build | The conversion took 2 hours 13 minutes before Orre compiled XD. All 1,057 files verified. A separate conversion from the 03 ZIP also checked the 19 affected venues and their previews. |
| Custom source | Orre accepted the local repository, built an arm64 XD executable and showed the matching custom revision. It retained the selection across a launcher restart. |
| Campaign | With the picker skipped in headless mode, **Play** in Orre started the generated game, created the private card directory and reached the XD title screen. |
| Restore | After **Use this release's** and **Update game**, Orre returned to the original XD revision. The stock game reached the title screen again. |

The [Terminal method](INSTALL.md#build-a-stock-kit-in-terminal) was used for stock builds. Orre’s own file picker worked during setup. The separate macOS prompts in `Create Packs.command` were not tested through completion. ZIPs were downloaded via HTTPS from GitHub. Browser-specific download or quarantine dialogs, live speakers, existing personal saves and other platforms were outside this test. Each gameplay preset was checked with `plan`. The complete gameplay ZIP supplied the fresh conversion.

### Battle playback on the fresh build

The generated game source tree, all 786 mod files, 97 previews, engine files, exhibition list and catalog matched the previous build that completed all 59 shows. The new game build passed the hidden AppKit picker checks for 59 shows, 97 previews and all three buttons. The separate routing test covered all 5,723 pairings.

We checked the picker and playback separately. Orre started the game from **Play**. The desktop automation could not operate its standalone macOS dialog directly. In a separate test app, we initialized AppKit before opening the same picker, selected **Malicious Moonsault + Guardian of Alola** at **Naranja Academy Court** and watched both moves finish and the next battle begin. This test app is only for verification.

We also replayed seven exhibitions offscreen using the launcher’s compiled game objects with an automated opening selection. They included Z-Moves in the Battle Royal Dome, G-Max Fireball at Wyndon Stadium, all three Battle Bond shows at Hulbury Stadium, Zippy Zap and Glitzy Glow at Naranja Academy Court, and Mega Evolution at Gateway Colosseum. The recorded mix contained the supplied theme from each transformation until switch, faint or battle end.
