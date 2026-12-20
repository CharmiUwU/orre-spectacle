# Installing Spectacle with Orre Launcher

[All downloads](../README.md#downloads) · [Original Orre Launcher 0.7.1](https://github.com/chasem-dev/orre-launcher/releases/tag/v0.7.1) · [Back to stock XD](#return-to-stock-xd)

You need an **Apple silicon Mac, the original Orre Launcher and your own games**. Orre builds and starts XD. The ZIPs on the Spectacle release are local conversion tools. Pick one of three routes.

| Goal | Follow |
|---|---|
| Play exhibitions with new moves, transformations and arenas | [Gameplay](#gameplay) |
| Add fixed appearances to the normal Pokédex | [Pokédex packs](#pokédex-packs) |
| Organize an existing set of 4× PNGs | [Texture packs](#texture-packs) |

> **Upgrading from Preview 1**
>
> If you saw `Invalid stadium converter revision` or `Venues failed checks`, extract the new [Preview 2 gameplay ZIP](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.2/Orre-11g-game-source-preview.zip) into a fresh folder. The separate 03 stadium installer is also fixed. Keep your private game paths and reuse the same work directory. Choose a new output name and use its actual path in Orre. If you only installed Pokédex or texture kits, those files are unchanged.

## Gameplay

### 1. Install the original launcher

Download [the official Mac ZIP](https://github.com/chasem-dev/orre-launcher/releases/download/v0.7.1/Colosseum-Launcher-0.7.1-mac-universal.zip). The app and archive still say **Colosseum Launcher**. When opened, the window says **Orre Launcher**.

1. Back up existing memory cards. Select **Pokémon XD** on the Play page.
2. Click **Download setup files**, then **Choose disc image**. Select your North American XD ISO.
3. Choose **Begin setup**. You can skip the optional later generations for this route. Let Orre finish downloading its tools and HD textures and building the game.
4. Look for **Ready to play**. Under **Settings → Graphics**, confirm the renderer is **Metal**. Start XD once to confirm it runs. Quit the game before changing sources.

| Start the standard setup | Check that XD is ready |
|---|---|
| ![XD installation at step three in Orre Launcher](screenshots/Orre-Setup.jpg) | ![Orre showing the standard XD Play button](screenshots/Orre-Ready.jpg) |

### 2. Get one gameplay installer

Choose the [complete gameplay ZIP](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.2/Orre-11g-game-source-preview.zip) or an [individual feature](../README.md#gameplay). The named ZIPs include `selection.txt`. GitHub’s automatic source archives require an explicit `--packs` choice.

Save the ZIP and [SHA256SUMS](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.2/SHA256SUMS) together. Compare the result of `shasum -a 256 filename.zip` with its line in the manifest, substituting your filename. Stop if they differ.

Extract the ZIP into a folder with plenty of room for the cache, built game and compiler. Use a short path. Keep the generated folder’s full path below 240 UTF-8 bytes, without semicolons. Keep this separate from Orre and your ROMs. Open Terminal in the **extracted folder containing `spectacle.py`**. To get there, type `cd` followed by a space, drag the folder into Terminal and press Return.

### 3. Prepare your tools and game paths

You need Xcode Command Line Tools, Python 3.12, Git, Node.js with npm, FFmpeg and `vgmstream-cli`. With [Homebrew](https://brew.sh/), install the tools you lack. The [vgmstream formula](https://formulae.brew.sh/formula/vgmstream) provides the audio command.

```sh
# Run this once if the Command Line Tools are missing. Finish the dialog first.
xcode-select --install
```

```sh
brew install python@3.12 git node ffmpeg vgmstream
```

From the extracted installer directory, verify the contents and create the Python environment. These commands use its parent directory for private files and outputs. Use a fresh parent directory on the first run.

```sh
shasum -a 256 -c SHA256SUMS
python3.12 -m venv ../orre-python
../orre-python/bin/python -m pip install numpy==2.5.5 scipy==1.18.1 Pillow==13.0.0
../orre-python/bin/python -I -B spectacle.py plan
cp -n inputs.example.json ../my-games.json
```

Edit `my-games.json` in a plain-text editor. Keep the double quotes around each path. Use absolute paths or paths relative to **the JSON file**. Set the paths listed by `plan`. Leave `theme` empty if you want the regular music. Keep this file private.

#### Input checklist

The engine and roster are shared, so each gameplay preset needs the base set below. Use separate **base** and **updated** RomFS roots. Use extracted folders and already decrypted data. Keep keys out of the installer.

| JSON key | Your input |
|---|---|
| `xd` | Full US Pokémon XD ISO, `GXXE01` |
| `colo` | Full US Pokémon Colosseum ISO, `GC6E01` |
| `usum` | Decrypted Ultra Sun `.3ds` image, `CTR-P-A2AA` |
| `pbr` | Extracted PAL Battle Revolution directory containing `common.fsys`, `pkx_001.fsys`, `menu_face.fsys`, `menu_pokemon.fsys` and `mes_common.fsys` |
| `sword-base` and `sword` | Base and updated Sword RomFS. Pick the folder **containing** `bin/`. |
| `scarlet-base` and `scarlet` | Base and updated Scarlet RomFS. Each contains `arc/`. |
| `za-base` and `za` | Base and updated Legends Z-A RomFS. Each contains `arc/`. |
| `arceus` | Legends Arceus RomFS containing `bin/` for cries |
| `pbr-stages` | Full gameplay or 03. Directory with all eleven PAL stage archives, `bf_00.fsys` through `bf_10.fsys` |
| `theme` | Optional for full gameplay or 08. Local audio to play from transformation until switch, faint or battle end |

The two ISO files must each be 1,459,978,240 bytes. For Scarlet and Z-A check for `arc/data.trpfs` and `arc/data.trpfd`. For base Sword check for `bin/archive/pokemon/`. The `hd` key is only used by the texture kits.

### 4. Build and verify

Run these from the same extracted folder. The first run downloads additional source tools. Our clean build took 2 hours 13 minutes on a busy M4 Max. It produced a 4.4 GiB Spectacle folder and an 8.3 GiB cache. Allow extra space for Orre, the compiler, temporary files and your own games. Your figures will vary. Full stadium conversion is memory intensive, particularly the Lumiose City venues. The game and stock installations each build their own caches. Leave Terminal open while they run.

```sh
../orre-python/bin/python -I -B spectacle.py build --inputs ../my-games.json --work ../orre-cache --out ../Spectacle
../orre-python/bin/python -I -B spectacle.py verify ../Spectacle
```

To combine selections, add `--packs 03,04` to **both** `plan` and `build` for stadiums with Z-Moves. Use `--packs all` for everything. Pick a fresh output name for each build and keep the same `--work` folder to reuse verified conversions.

Verify the generated directory before browsing it in Finder. The verifier checks for extra files as well as missing ones. After `Verified`, open `../Spectacle/Catalog/index.html` to check your shows and arenas. Print your full repository path with this command.

```sh
(cd ../Spectacle/Orre-11g.git && pwd -P)
```

### 5. Point Orre at the local game

Select **XD → Settings → Manage game → Game source**. An easy shortcut is to type `Game source` in **Search settings** and expand the result. Save a copy of the previous fields first.

| Field | Value |
|---|---|
| Game repository | Paste the full local path printed above. It ends with `Spectacle/Orre-11g.git`. |
| Branch, tag or commit on the Game row | `spectacle-11g` |
| Decomp repository | Leave empty |
| Branch, tag or commit on the Decomp row | Leave empty |

![Original Orre Launcher with an example Game repository path, spectacle-11g and blank Decomp inputs](screenshots/Orre-Game-source.jpg)

The example path in this screenshot is illustrative. The gray Decomp URL and `master` are placeholders. The public GitHub URL points to the installer code. Orre needs the local path you just printed.

Click **Use this source**. Wait for **Update ready** and a **Building from custom** message. Search settings for **Update game**, click that button and wait for **Ready to play**. The version at the top should now say **Game custom** followed by a short revision. Your revision may differ from ours.

![Play page showing Game custom, the spectacle-11g source and Ready to play after the rebuild](screenshots/Orre-Custom.jpg)

Keep the **entire Spectacle folder** in place. The repository reads its generated data from neighboring folders. The cache is separate and can be removed after the build exits if you need the space.

### 6. Play

Press **Play**. Give XD time to load the expanded roster and cries. In the **Spectacle 11g** dialog, choose **Opening battle** and **Venue**. The complete edition shows 59 exhibitions and 97 stadiums. Try **Malicious Moonsault + Guardian of Alola** at **66 · Battle Royal Dome**.

- **Watch battle** plays the selected show and continues through the list. Exhibitions never save.
- **Play XD** starts the campaign with a separate card.
- **Quit** closes the picker. To change your opening selection after starting, quit XD and launch it again.

[Browse all the matchups and stadiums](EXHIBITIONS.md)

![Exhibition picker with battle and arena selectors](screenshots/Picker.png)

Spectacle uses a private card under `~/.orre-spectacle-11g`. Keep it backed up. The original launcher's save editor, trades and online features use the regular game. Return to the stock source for those features.

## Pokédex packs

Use this route to add Pokémon to normal battles. They start in the listed form. For an in-battle transformation with music, choose [gameplay](#gameplay) instead.

1. In Orre, set up the **US Colosseum** disc first. Then set up XD if you want to use the packs there. The Pokédex relies on Colosseum’s data for these add-ons.
2. Choose [one Pokédex kit](../README.md#pokédex). Install Python 3.11 or newer, Git, Node.js and FFmpeg. Switch sets also need npm and Xcode Command Line Tools. Allow internet access for the first build.
3. Verify and extract the ZIP. Use the [Terminal method below](#build-a-stock-kit-in-terminal) or open **Create Packs.command** to choose the files and a new output directory in macOS.
4. With the game closed, choose **Pokédex → Open Pokémon packs folder** in Orre. Copy the individual `orre-*` directories inside your output’s `Stock/mods/pokemon` into the folder Orre opens. Move older copies aside first. Keep the names intact.
5. Choose **Reload**, then search by name. With only the Ash-Greninja pack, a clean Pokédex goes from **386 to 387**. With all eight sets and no other packs, we saw **900 Pokémon** and the **Packs 514** filter. Select it and choose a form to check its model.

| Ash-Greninja alone | All eight sets |
|---|---|
| ![Orre listing Ash-Greninja as entry 387 with its 3D model and the Reload button](screenshots/Orre-Ash.jpg) | ![Orre showing the full set of 514 added Pokémon in the Pokédex](screenshots/Orre-Roster.jpg) |

For Ash-Greninja, the folder Orre opens should contain this path.

```text
orre-ash/
└── 658-ash-greninja/
    └── pokemon.json
```

If you install the complete set after trying a smaller one, move the smaller set out first. A stock save may depend on the packs it was created with. Keep your earlier backup.

## Texture packs

Orre’s own setup already offers HD textures. The [optional kits](../README.md#textures) organize an existing collection of 4× PNGs. They only need Python 3.11 or newer.

1. Verify and extract the kit. Use [Terminal](#build-a-stock-kit-in-terminal) or **Create Packs.command**. For the input, choose the **parent** of `xd-upscale-4x`, `pbr-upscale-4x` or `usum-upscale-4x`. The complete kit needs all three in that parent.
2. With XD closed, choose **Settings → Graphics → Custom textures → Open custom textures folder**. Copy the individual `orre-*-4x` folders from the output’s `Stock/custom-textures` into the folder Orre opens.
3. Launch XD. Custom replacements take priority over matching HD textures. To check the count, open **Activity log** and look for the custom texture pack line.

![Graphics settings in Orre showing the Open custom textures folder button](screenshots/Orre-Textures.jpg)

In our three-set test Orre indexed **22,429** replacements from 22,580 PNGs. The folders shared 140 filenames and XD skipped 11 textures by design. Your count depends on your collection.

## Build a stock kit in Terminal

This works for both types of stock kit and skips the file dialogs. Use a named release ZIP. Open Terminal in the extracted folder containing `stock.py`. Paths in the JSON file are relative to that file or absolute. Keep the file outside the installer folder.

1. Check the ZIP against [SHA256SUMS](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.2/SHA256SUMS). Check the extracted files and list the inputs.

```sh
shasum -a 256 -c SHA256SUMS
python3 -I -B spectacle.py plan
```

2. Save a plain-text `player.json` **one directory above** the extracted installer. For Ash-Greninja you need just these two entries. Replace the example paths with your own.

```json
{
  "colo": "Games/Colosseum-USA.iso",
  "usum": "Games/Ultra-Sun-decrypted.3ds"
}
```

For a smaller Pokédex kit, use only the keys printed by `plan`. For the complete Pokédex, also include `sword-base`, `sword`, `scarlet-base`, `scarlet`, `za-base` and `za`. See the [input checklist](#input-checklist). If you want additional cries, include `arceus`, install `vgmstream-cli` and add `--with-cries` to the `stock.py` command. This option is exclusive to the complete Pokédex.

For any of the texture kits use this instead, replacing `Textures` with the parent folder of the upscales.

```json
{"hd": "Textures"}
```

3. Run the build and check the result. Use a new output path each time.

```sh
python3 -I -B stock.py --inputs ../player.json --out ../StockOutput
python3 -I -B spectacle.py verify ../StockOutput
```

After **Verified**, copy the folders to Orre following [Pokédex packs](#pokédex-packs) or [Texture packs](#texture-packs). Leave out the enclosing `Stock` folder.

## Troubleshooting

| Symptom | What to check |
|---|---|
| A tool or module is missing | Run the gameplay commands with `../orre-python/bin/python`. Check `command -v git node npm ffmpeg vgmstream-cli`. |
| The builder reports a missing input | Compare `plan` with the keys in `my-games.json` and check the [directory layout](#input-checklist). |
| A build stopped midway | Keep `orre-cache` and retry with a new `--out` path. Use a fresh cache after a checksum failure. |
| Orre rejects the source | Use the full local repository path, the exact branch and blank Decomp fields. Keep the install path short and avoid semicolons. |
| File dialogs do not open | Use the [Terminal instructions](#build-a-stock-kit-in-terminal) from a named ZIP. |
| The picker is missing | Select XD, check which source Orre is using and wait for the rebuild to complete. A stock Pokédex folder alone keeps normal battle behavior. |
| A stock pack is absent | Set up Colosseum, check the folder depth and click **Reload**. For Ash, the path inside the packs folder ends in `orre-ash/658-ash-greninja/pokemon.json`. |
| Compiled size warning | Remove overlapping copies and load fewer Pokémon packs. |

## Return to stock XD

1. Quit XD. Click **Custom Game Source** beneath **Play**. You can also search for **Game source** in Settings and expand it.
2. Choose **Use this release's** to return to Orre’s standard game. If you previously used a different fork, restore your saved fields and choose **Use this source**.
3. Search for **Update game** and click it. Wait until the original game version is visible at the top and start XD again. Our test went from **Game custom** back to **Game 2026.12.11.xd1**. Wait for **Ready to play**, even if the activity log says the build has finished. Check the usual card before removing your Spectacle installation. Keep a backup of the separate campaign card.

For stock packs, close the game and move just the folders you added out of their destinations. Restore any earlier copies and reload the Pokédex. In the clean test, removing all eight packs restored **386** entries. Removing the three texture folders brought back Orre’s standard textures on the next launch. Check your saves before removing the generated data or your backups.
