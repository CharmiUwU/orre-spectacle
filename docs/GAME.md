# Orre Spectacle 11n · Gameplay installer

Build your own private XD game source for the [original Orre Launcher](https://github.com/chasem-dev/orre-launcher) on Apple silicon macOS with Metal. Orre builds and launches the game. No extra launcher, AI service or broadcast software is needed.

## Choose what to install

Every gameplay ZIP contains the same source recipes. Its selection.txt sets the default. Download one ZIP. To change the selection, add `--packs 03,04` to both `plan` and `build` for stadiums with Z-Moves, or `--packs all` for everything. A checkout from GitHub needs an explicit selection.

| Selection | Includes |
|---|---|
| all | 59 offline exhibitions, 97 arenas and all components. 10 only takes part when your inputs name the trainers' models |
| 00 or 01 | Game source, picker, searchable catalog and the newest models, pictures and sizes of 1,522 looks. Each needs the other. |
| 02 | Shared effects library for the base game source. Use 04, 05 or 06 to turn on the corresponding battle features. |
| 03 | 53 additional stadiums, 44 original venues and rotation |
| 04 | Z-Moves with 52 attack variants, 34 trainer dances and Z-Power |
| 05 | Dynamax and Gigantamax with entrances and 52 move keys |
| 06 | Animations for the regular moves of all generations, status, stat changes, weather and items |
| 07 | Mega Evolution and Primal Reversion |
| 08 | Battle Bond with optional transformation music |
| 09 | 737 item icons |
| 10 | Trainers of Pokémon Masters EX for the exhibitions, from your own models |

The builder adds 00 and 01 to every gameplay selection. It adds 02 for 04, 05 or 06. The game is compiled with tables read from the move scripts, so every selection converts the moves once and takes about as long as the complete edition. Feature ZIPs run separately. To combine features, use one build with a comma-separated list. Keep the complete output together.

## Prepare local files

Set up US XD in Orre first and back up your cards. Install Xcode Command Line Tools, Python 3.12, Git, Node.js with npm, FFmpeg and vgmstream-cli. The first run downloads pinned tools and can take a while. Allow room for your game files, temporary conversions, the compiler and the generated game. Keep all of them outside the installer.

Copy `inputs.example.json` to `../my-games.json`. Use paths relative to that JSON file or full local paths. Keep each base game separate from its update. Supply only your own games and already decrypted or extracted data. The converter accepts no keys. The shared roster and engine require the following games even if you choose just one feature. The `plan` command lists the required inputs.

| JSON key | Input |
|---|---|
| xd, colo | Full US GameCube discs GXXE01 and GC6E01 in ISO format |
| usum | Decrypted Ultra Sun cartridge image, CTR-P-A2AA |
| pbr | Extracted PAL Battle Revolution files folder with common.fsys, pkx_001.fsys, menu_face.fsys, menu_pokemon.fsys and mes_common.fsys |
| pbr-stages | Only for 03 or all. Folder with the eleven PAL archives bf_00.fsys through bf_10.fsys |
| sword-base, sword | Base and updated Sword RomFS roots with bin/ |
| scarlet-base, scarlet | Base and updated Scarlet RomFS roots with arc/ |
| za-base, za | Base and updated Legends Z-A RomFS roots with arc/ |
| arceus | Legends Arceus RomFS root with bin/ |
| theme | Optional local track for 08 or all. Leave empty to keep regular music. The override ends on switch, faint or battle end. |
| masters | Only for 10, optional for all. Folder with one folder for each trainer of Pokémon Masters EX, a .pmx model and its pictures in it |
| trainers | Optional for 10 and all. A text file with the trainers to convert, two on each line. Without it you get the 38 trainers of `builders/masters-source/trainers.txt` |

## Build

Open Terminal in the extracted gameplay ZIP folder. Verify the files before running the scripts. Create the Python environment once.

```sh
shasum -a 256 -c SHA256SUMS
python3.12 -m venv ../orre-python
../orre-python/bin/python -m pip install numpy==2.5.5 scipy==1.18.1 Pillow==13.0.0
../orre-python/bin/python -I -B spectacle.py plan
../orre-python/bin/python -I -B spectacle.py build --inputs ../my-games.json --work ../orre-cache --out ../Spectacle
../orre-python/bin/python -I -B spectacle.py verify ../Spectacle
```

Choose a new output folder outside the cache. You can reuse the cache when changing selections. If a checksum fails, use a fresh cache and check the game region, revision and folder layout. For a repeatable installation, keep the output path short and free of semicolons. Continue after verification reports success.

## Launch and roll back

1. Close XD. Record your existing game source, branch and decomp settings. Open `Spectacle/Catalog/index.html` to see the installed choices.
2. Open **XD → Settings → Manage game → Game source** in Orre. Paste the full local path to **Spectacle/Orre-11n.git** into **Game repository**. Enter `spectacle-11n` for the branch. Clear both Decomp overrides. Select **Use this source**. Then choose **Update game** in Settings to build XD for Metal. You can also choose **Update & play** on the Play page when offered.
3. Press **Play**. Choose a battle and arena, then **Watch battle**. The exhibition runs automatically. Use **Play XD** for the campaign or **Quit** to cancel. Close and restart XD to change the opening choice. With the trainers' pack, `Spectacle/Trainers.txt` says who may appear.
4. To undo, close XD. Restore your previous source, branch and overrides, or choose **Use this release's** for the standard game. Choose **Update game** again. Confirm your normal saves are present before removing the generated folder. Keep your separate `~/.orre-spectacle-11n` cards until you have backed them up.

See the [illustrated installation guide](https://github.com/CharmiUwU/orre-spectacle/blob/main/docs/INSTALL.md) for screenshots and troubleshooting.

## Compatibility and credits

This is an offline preview for Orre 0.7.0 and 0.7.1. Keep your game files, conversions, cache, local Git repository and optional music private.

Orre Launcher by Chase Myers provides the original parser and conversion tools. See `tools/stock/ORRE-LICENSE`. The pipeline also uses StarsMmd’s GameCube model tools, SPICA format references, Pokémon Showdown data via @pkmn/dex, ooz, sse2neon, bcdec and wwiser. See `tools/common.py` for upstream revisions.
