# Orre Spectacle 11g

Play offline exhibitions in Pokémon XD with the [original Orre Launcher](https://github.com/chasem-dev/orre-launcher) on an **Apple silicon Mac**. Pick a battle and a stadium, or start the campaign. The full edition includes 59 exhibitions, 97 venues and the battle effects shown below.

**[Download the complete gameplay installer](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.1/Orre-11g-game-source-preview.zip)** · [All 25 downloads](https://github.com/CharmiUwU/orre-spectacle/releases/tag/11g-preview.1) · [Setup guide](docs/GAME.md) · [SHA-256 checksums](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.1/SHA256SUMS)

These downloads are **local builders**. You supply your own games. The scripts convert the files on your Mac and Orre launches XD. The first build downloads development tools and upstream source. You can play offline without a second launcher, an account or an AI server.

![The exhibition picker with team previews and stadium controls](docs/screenshots/Picker.png)

## Choose an install

| I want to… | Download | Where it goes in Orre |
|---|---|---|
| Watch battles with new moves, transformations and stadiums | [Full gameplay](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.1/Orre-11g-game-source-preview.zip) or [individual features](#gameplay-downloads) | XD → Settings → Manage game → Game source |
| Choose Pokémon that start in a particular form | [All 514 Pokédex entries](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.1/Orre-11g-stock-full-preview.zip) or [smaller sets](#pokédex-and-texture-downloads) | Pokédex → Open Pokémon packs folder |
| Install existing 4× upscales | [All three HD sets](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.1/Orre-11g-hd-preview.zip) or [one set](#pokédex-and-texture-downloads) | Settings → Custom textures |

The gameplay edition includes its own roster. The Pokédex sets are a separate option for stock battles. For example, **Battle Bond** transforms Greninja during play and can change the music. **Stock Ash-Greninja** starts with that appearance and uses the stock battle rules.

## Gameplay quick start

1. Set up US XD in Orre 0.7.0 or 0.7.1, back up your saves and close XD. Read the [input list](docs/GAME.md#prepare-local-files) before downloading. Even a single gameplay feature uses the shared engine and roster.
2. Download one gameplay ZIP. Compare `shasum -a 256 filename.zip` with the corresponding line in [SHA256SUMS](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.1/SHA256SUMS). Extract the ZIP outside Orre. Open Terminal in the extracted folder.
3. Follow the [build commands](docs/GAME.md#build) to set up Python 3.12 and the conversion tools. Copy `inputs.example.json` to a private location, enter your game paths and run `spectacle.py plan`. Build into a new folder and run `spectacle.py verify` on it.
4. In Orre, record the previous Game source and Decomp settings. Set **Game repository** to the full local path ending in `Spectacle/Orre-11g.git` and **Branch** to `spectacle-11g`. Clear both Decomp overrides and click **Use this source**. Let Orre build XD for Metal.
5. Press **Play**. Choose a show, select an arena and click **Watch battle**. Open `Spectacle/Catalog/index.html` to browse the installed choices. Restart XD to choose a new show.

Use the generated repository on your Mac for step 4. Keep that entire output folder in place. The public GitHub repository contains the tools for building it.

### Games you supply

| Used by | Required files |
|---|---|
| Every gameplay selection | US XD and Colosseum ISOs, a decrypted Ultra Sun cartridge image, PAL Battle Revolution files, Legends Arceus RomFS and separate base and updated RomFS folders for Sword, Scarlet and Legends Z-A |
| Stadiums or full gameplay | The eleven PAL Battle Revolution stage archives |
| Battle Bond or full gameplay | Optional local music file. Leave `theme` empty to keep the normal battle music. |

See [exact regions, filenames and folder layout](docs/GAME.md#prepare-local-files). Use already extracted files where requested. The builder accepts no keys. Keep your inputs, generated packs, local Git repository and music private.

## Gameplay downloads

Choose **one** ZIP. Each has a preset in `selection.txt` and includes the recipes for all gameplay components. To combine choices, add `--packs 03,04` to both `plan` and `build` for stadiums and Z-Moves, or `--packs all` for everything. Supply an explicit selection if you cloned this repository.

| Download | What it adds |
|---|---|
| [All gameplay](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.1/Orre-11g-game-source-preview.zip) | All ten components in one build |
| [00 · Game source](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.1/Orre-11g-00-engine-preview.zip) | Exhibition picker, searchable catalog and separate save directory |
| [01 · Roster](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.1/Orre-11g-01-roster-preview.zip) | Expanded species, forms and size settings |
| [02 · Shared effects](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.1/Orre-11g-02-effects-preview.zip) | Cameras, models, particles and sound library |
| [03 · Stadiums](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.1/Orre-11g-03-stadiums-preview.zip) | 53 new arenas alongside 44 XD venues, with previews and rotation |
| [04 · Z-Moves](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.1/Orre-11g-04-z-moves-preview.zip) | Z-Power, 52 attack variants and 34 trainer dances |
| [05 · Dynamax and Gigantamax](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.1/Orre-11g-05-dynamax-preview.zip) | Transformations, entrances and 52 Max move keys |
| [06 · Regular moves](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.1/Orre-11g-06-moves-preview.zip) | 514 animations for 494 moves |
| [07 · Mega and Primal](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.1/Orre-11g-07-mega-preview.zip) | Mega Evolution and Primal Reversion |
| [08 · Battle Bond](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.1/Orre-11g-08-battle-bond-preview.zip) | Ash-Greninja and optional music until switch, faint or battle end |
| [09 · Item icons](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.1/Orre-11g-09-items-preview.zip) | 737 item pictures |

The builder always includes 00 and 01 together. Selecting 04, 05 or 06 adds 02 automatically. Z-Moves alone use a smaller effects library. Selecting 02 alone builds the library and leaves the three battle features off.

### In the game

These screenshots are from the 11g development build. The picker above was captured offscreen.

| Battle Royal Dome | Guardian of Alola |
|---|---|
| ![Battle Royal Dome](docs/screenshots/Battle-Royal-Dome.jpg) | ![Guardian of Alola](docs/screenshots/Guardian-of-Alola.jpg) |
| **G-Max Fireball** | **Battle Bond** |
| ![G-Max Fireball](docs/screenshots/G-Max-Fireball.jpg) | ![Ash-Greninja](docs/screenshots/Ash-Greninja-Battle-Bond.jpg) |

## Pokédex and texture downloads

These installers create folders for the original launcher. The Pokédex kits all require a **US Colosseum ISO**. The last column lists additional inputs. The texture kits need existing upscales and arrange them for Orre.

| Download | Entries | Additional input |
|---|---:|---|
| [All eight Pokédex sets](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.1/Orre-11g-stock-full-preview.zip) | 514 | All game inputs in the Pokédex rows below |
| [All four Ultra Sun sets](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.1/Orre-11g-stock-preview.zip) | 148 | Decrypted Ultra Sun |
| [Ash-Greninja](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.1/Orre-11g-stock-ash-preview.zip) | 1 | Decrypted Ultra Sun |
| [Special forms](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.1/Orre-11g-stock-special-preview.zip) | 6 | Decrypted Ultra Sun |
| [Regional forms](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.1/Orre-11g-stock-regional-preview.zip) | 91 | Decrypted Ultra Sun |
| [Mega and Primal](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.1/Orre-11g-stock-mega-preview.zip) | 50 | Decrypted Ultra Sun |
| [Generations 8 and 9](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.1/Orre-11g-stock-later-preview.zip) | 218 | Base Sword, base and updated Scarlet |
| [Later alternate forms](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.1/Orre-11g-stock-variants-preview.zip) | 66 | Base Sword, base and updated Scarlet |
| [G-Max forms](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.1/Orre-11g-stock-max-preview.zip) | 33 | Updated Sword |
| [Z-A Mega forms](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.1/Orre-11g-stock-za-preview.zip) | 49 | Base and updated Legends Z-A |
| [All three 4× texture sets](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.1/Orre-11g-hd-preview.zip) | 22,580 | All three folders below |
| [XD textures](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.1/Orre-11g-hd-xd-preview.zip) | 12,029 | `xd-upscale-4x` |
| [Battle Revolution textures](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.1/Orre-11g-hd-pbr-preview.zip) | 4,964 | `pbr-upscale-4x` |
| [Ultra Sun textures](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.1/Orre-11g-hd-usum-preview.zip) | 5,587 | `usum-upscale-4x` |

1. Back up your saves and quit XD. Install Python 3.11 or newer. For Pokémon, install Git, Node.js and FFmpeg. Switch conversions also use npm and Xcode Command Line Tools.
2. Verify and extract the selected ZIP, then open **Create Packs.command** or run `python3 -I -B stock.py` inside its folder. Choose your inputs and an output location. For textures choose the parent of the 4× folders. Finder opens the generated packs after verification.
3. For Pokémon, copy the `orre-*` folders from `Stock/mods/pokemon` to **Pokédex → Open Pokémon packs folder**. Click **Reload**. For textures, copy the `orre-*-4x` folders from `Stock/custom-textures` into **Settings → Custom textures**. Keep the names intact and move older copies aside first.

For the complete Pokédex set with additional cries, run `python3 -I -B stock.py --with-cries` inside the full kit. This needs your Legends Arceus RomFS and `vgmstream-cli`. The combined set uses Z-A models for Sceptile, Swampert and Rayquaza. The four-set bundle uses Ultra Sun models. Mega Malamar is reduced to fit the stock 8 MiB limit.

## Troubleshooting and removal

- **Build stopped** — Check the region, folder layout, tool versions and space for the inputs, cache, generated game and compiler. Reuse the work folder with a fresh output path. If a checksum fails, check the download and use a fresh cache.
- **Missing features** — Check `selection.txt` and the generated catalog. Confirm that Orre is using the local `spectacle-11g` branch. For a stock size warning, try fewer packs.
- **Return to stock XD** — Quit XD, restore the previous Game source, branch and Decomp settings and rebuild. Verify your usual saves before removing the output. Keep the separate `~/.orre-spectacle-11g` cards backed up.
- **Remove stock packs** — Move only the folders you added out of Orre and reload. Restore any folders you backed up.

## Preview status

Tested on Apple silicon macOS with both launcher versions’ source and pack readers and an Orre 0.7.1 native build. Across offscreen tests, all 59 exhibitions finished and every one of the 52 Z-Move variants and 52 Max move keys played. Picker routing covers all 5,723 show and venue pairs. Only selected combinations were played through. Some portraits, models and trainer poses differ from the development build. Audio decoding can also produce small sample differences. Interactive first-run dialogs and other platforms remain unverified.

## Credits

[Source revisions and testing notes](docs/SOURCES.md)

[Orre Launcher](https://github.com/chasem-dev/orre-launcher) by Chase Myers supplies the pack parser and converters. See the [MIT notice](tools/stock/ORRE-LICENSE). Additional tools include [GameCube model tools](https://github.com/StarsMmd/Blender-Addon-Gamecube-Models) by StarsMmd, [SPICA](https://github.com/gdkchan/SPICA) format references and [Pokémon Showdown data via @pkmn/dex](https://github.com/pkmn/ps). Pinned upstream revisions are in [tools/common.py](tools/common.py). No ROMs, texture packs, keys or soundtrack are included in the preview kits. Keep converted data local.
