# Shadow Stones • Spectacle Edition

Play both stories with the 11g battle engine in the [original Orre Launcher 0.7.1](https://github.com/chasem-dev/orre-launcher/releases/tag/v0.7.1). This offline preview is for **Apple silicon Macs with Metal**. Start a new game on each private card.

[Download the campaign builder](https://github.com/CharmiUwU/orre-spectacle/releases/download/shadow-stones-spectacle-preview.1/Shadow-Stones-Spectacle.zip) · [Get the full 11g builder](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.2/Orre-11g-game-source-preview.zip) · [See the required game files](https://github.com/CharmiUwU/orre-spectacle/blob/main/docs/GAME.md#prepare-local-files)

## What you’ll encounter

Evice sends out Salamence at Realgam Tower. Lovrina has an Audino with Audinite at the Cipher Lab. Get a Snag Ball ready before they Mega Evolve. If you snag a Mega and win, the Pokémon returns to its base form with its stone. The story, maps and cutscenes follow the original adventures.

| Campaign changes | Colosseum | XD |
|---|---:|---:|
| Original Shadow Pokémon retained | 48 | 83 |
| Added Shadow Pokémon | 48 | 44 |
| Shadow Pokémon carrying Mega Stones, including returning holders | 47 | 45 |
| Added Battle Bond Greninja encounters | 1 | 1 |
| Trainer selections for Dynamax or Gigantamax across story and competition teams | 33 | 33 |
| Trainer selections for Z-Moves | 18 | 18 |

Counts overlap. The two Greninja are part of the added Shadows. Two of XD’s original Shadows carry stones. Trainers can use an item or lose a turn before they can transform. The game still decides which action they take.

Both games check for the v5 Mega Evolution animation. The engine includes 49 additional Mega forms. The campaign leaves protected encounters and legendary partners in place. Shops carry 128 items across the stone and crystal lists. The two local guides list the shops and special opponents, including **spoilers**.

| Feature | Colosseum | XD |
|---|---|---|
| New Mega Evolution animation, Battle Bond and optional theme | Yes | Yes |
| Z-Moves | Attack effects, without the XD trainer dance | Attack effects and trainer dances |
| Dynamax, Gigantamax forms and Max Moves | Battle mechanics with Colosseum presentation | 11g entrances and attacks |
| Ordinary moves | Colosseum presentation | 11g move library |
| Battlefields | Original arenas | Additional stadiums in selected battles and a Mt. Battle rotation |

## 1. Prepare your games

Back up your cards and set up both US games in Orre. Use full revision 0 GameCube ISOs. You need Git, Node.js 22 or later, npm, Python 3.12, Xcode Command Line Tools, FFmpeg and vgmstream-cli. Downloads during setup require internet access. Gameplay runs offline.

The full build also needs your own **Ultra Sun, Battle Revolution (PAL), Sword, Scarlet, Legends Z-A and Legends Arceus** data. See the [input table](https://github.com/CharmiUwU/orre-spectacle/blob/main/docs/GAME.md#prepare-local-files) for exact folders, regions, base games and updates. Game files, executable builds, keys and music are excluded from the download.

Extract the full **11g Preview 2 gameplay ZIP** and follow [Prepare local files and Build](https://github.com/CharmiUwU/orre-spectacle/blob/main/docs/GAME.md#build) through the verify step. Keep the default selection of all modules. You can use the optional `theme` field in your input JSON to supply your own Battle Bond track. Stop after verification. Already have a verified full Preview 2 folder containing `Orre-11g.git` and `mods`? You can reuse it.

## 2. Build the two campaigns

Extract **Shadow-Stones-Spectacle.zip** next to the `Spectacle` folder. Open Terminal in the extracted folder containing `story-engine`, `campaign` and `SHA256SUMS`. Keep both folders from the ZIP together. Replace the two example ISO paths with your own.

```sh
shasum -a 256 -c SHA256SUMS
../orre-python/bin/python -I -B story-engine/build.py \
  --kit ../Spectacle \
  --colo "/Volumes/Games/Colosseum-USA.iso" \
  --xd "/Volumes/Games/XD-USA.iso" \
  --out ../Shadow-Stones
```

Choose an unused output folder outside Spectacle. The builder fetches the pinned Orre 0.7.1 story tools, reads your discs, verifies the compiled teams and creates two local Git repositories. It prints both absolute paths. Keep **both** the full Spectacle and Shadow-Stones folders where they are. Moving them changes the paths the game needs.

## 3. Play in Orre

1. Close the game and record the current Game source and Decomp settings. Turn off any Story editor imports and randomizer. Leave the generated `.in` files in place. The new game source loads the matching file automatically.
2. Select a game in Orre. Open **Settings → Manage game → Game source**. Paste the matching full path printed by the builder into **Game repository**.
3. Enter `shadow-stones` in the Game branch or ref field. Clear both Decomp overrides. Choose **Use this source**, then **Update game** and **Play**. Repeat for the other game. The [illustrated source settings](https://github.com/CharmiUwU/orre-spectacle/blob/main/docs/INSTALL.md#gameplay) show the same controls for the exhibition edition. Use the paths below for story mode.

| Selected game | Game repository ends with | Private save location | Encounter guide in the output folder |
|---|---|---|---|
| Colosseum | `Shadow-Stones-colosseum.git` | `~/.orre-shadow-stones-colosseum` | `colosseum-guide.txt` |
| XD | `Shadow-Stones-xd.git` | `~/.orre-shadow-stones-xd` | `xd-guide.txt` |

**Press R in the move list** to arm or cancel a special action. A compatible Mega Stone or Z-Crystal takes priority over Dynamax. Battle Bond triggers when an eligible Greninja scores a knockout. Switching out, fainting or ending the battle restores normal music.

### If the wrong animation plays

The stock Story editor version uses the stock renderer. Check that the repository name matches the selected game and that the ref says `shadow-stones`. Run **Update game** again. If the exhibition chooser appears, Orre is still pointed at the exhibition build. If the builder reports a missing effect, verify the full 11g folder and build into a fresh destination.

### Return to the stock game

Close the game. Restore the previous source and overrides in each game, or choose **Use this release's** and then **Update game**. Keep your separate campaign cards backed up. The extended species and item numbers are specific to this edition. Use the stock builds for multiplayer, trading and save editing.

### Preview testing

Both game sources were resolved through Orre 0.7.1, built with its macOS build script and checked in isolated, directly selected encounters. The test parties and captures use controlled inputs. These checks cover sample fights, compiled data and switching the source back. Neither campaign has had a complete start-to-credits playthrough.
