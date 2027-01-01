# Orre Spectacle · Stock packs

**Local preview for Apple silicon Macs.** This kit makes folders for the original Orre Launcher from files you supply. No game data is included. The game, your saves and Orre settings stay untouched while the builder runs.

**This download prepares %%PACK%%.** For the Pokédex, “fixed form” means the Pokémon already has that appearance when you choose it. The stock game provides the battle rules. Transformations during battle, music changes, new stadiums and the exhibition picker require the separate Game source edition, which is still in development.

## Create the folders

1. Configure your US copies of Colosseum and XD in Orre. Quit the game and back up your saves before changing your packs.
2. Install Python 3.11 or later. Pokédex builds also need Git, Node.js, FFmpeg and internet access for the first conversion. With Homebrew you can install the tools with `brew install python node git ffmpeg`. Texture builds use only Python and your local texture folders.
3. Extract this ZIP outside Orre. Open **Create Packs.command**. If you prefer Terminal, open the extracted directory and run `python3 -I -B stock.py`.
4. For Pokémon, select an unmodified US Colosseum ISO (GC6E01) and the inputs listed below for your kits. The prompts ask only for the selected inputs. For textures, choose the folder containing the relevant `xd-upscale-4x`, `pbr-upscale-4x` or `usum-upscale-4x` folders. The builder does not accept keys.
5. Select an output location outside the builder. A new timestamped folder is created. After validation, Finder opens the folder containing the finished packs.

## Inputs by kit

| Kit | Additional inputs after Colosseum |
|---|---|
| Ash, Battle, Alternate or Mega and Primal | Already decrypted Ultra Sun cartridge image (CTR-P-A2AA) |
| G-Max | Updated Sword RomFS with `bin/archive` |
| Generations 8 and 9, or their later alternate forms | Base Sword RomFS, base Scarlet RomFS and updated Scarlet RomFS |
| Legends Z-A Mega forms | Base and updated Legends Z-A RomFS |
| All 514 entries | All of the game inputs above |

Switch conversions need the Xcode command line tools and npm (included with Node). Keep base and updated trees separate. Select the directory that contains `bin` for Sword or `arc/data.trpfs` and `arc/data.trpfd` for Scarlet and Z-A. Keep internet access available for the first run. Allow extra space and time for the first collection build. Model conversions are cached. Later sets omit extra cry files by default. The new Switch conversions are still previews. Visual differences from the development build are possible.

### Optional cries for all eight sets

For the complete 514-entry download, run `python3 -I -B stock.py --with-cries` in its extracted directory to add the later cries. This option also needs your Legends Arceus RomFS and `vgmstream-cli` on the command path. This step reads local voice banks and may add several minutes. The game soundtrack is separate.

## Add them to Orre

- **Pokédex → Open Pokémon packs folder** opens the destination. Copy each generated `orre-*` folder directly into it. For example, `mods/pokemon/orre-ash/658-ash-greninja/pokemon.json` should exist after adding Ash. Click **Reload**. Keep folder names unchanged so your game can remember the entries.
- For textures, use **Settings → Custom textures** and copy each `orre-*-4x` folder there. Existing packs can override the same textures.
- If any destination already exists, move your earlier copy somewhere safe before continuing. Never merge two versions. The source ZIP itself is not a Pokédex folder.

| Pokédex folder | Entries |
| --- | ---: |
| orre-ash | 1 |
| orre-special | 6 |
| orre-regional | 91 |
| orre-mega | 50 |

Three Mega forms use Ultra Sun models here. Sceptile, Swampert and Rayquaza used later models in the development build. A pack with many additional species can exceed Orre’s compiled size limit. Try fewer packs if Orre warns about the limit.

## Check or undo

From the extracted kit, run `python3 -I -B spectacle.py verify "/path/to/Orre-output"` against the whole local output. If verification fails, rebuild to a new directory. You can rerun with the same inputs after an interrupted build. To undo, close XD, move just the added folders out of Orre, restore any backups and reload. Keep a compatible save from before installing the packs. The local build cache in `~/Library/Caches/Orre-Spectacle` can be removed after closing the builder.

## Credits

The builder uses [Orre Launcher](https://github.com/chasem-dev/orre-launcher) by Chase Myers, including the 3DS converter and original pack parser. See [its MIT notice](https://github.com/CharmiUwU/orre-spectacle/blob/main/tools/stock/ORRE-LICENSE). The converter downloads the pinned [GameCube model tools](https://github.com/StarsMmd/Blender-Addon-Gamecube-Models) by StarsMmd locally and checks the archive digest. No copies of those tools, games, textures, sounds or models are bundled. See the [3DS format reference](https://github.com/gdkchan/SPICA) by gdkchan. Keep the resulting game data local.

The later kits use generation data from [@pkmn/dex](https://github.com/pkmn/ps) with npm version and integrity locks. The Switch model builders compile pinned [ooz](https://github.com/powzix/ooz), [sse2neon](https://github.com/DLTcollab/sse2neon) and [bcdec](https://github.com/iOrange/bcdec) sources locally. These tools retain their respective upstream licenses. No compiled converter is distributed.
