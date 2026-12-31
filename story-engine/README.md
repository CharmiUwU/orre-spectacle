# Shadow Stones • Spectacle Edition

**Preview 4** gives every Mega form its own motion as the shell breaks open. The camera follows the new form through the reveal, the cry plays, and the Pokémon settles into its battle stance. Play both stories in the [original Orre Launcher 0.7.1](https://github.com/chasem-dev/orre-launcher/releases/tag/v0.7.1). This offline preview is for **Apple silicon Macs with Metal**. Start a new game with each private card on a first install.

[Download the campaign builder](https://github.com/CharmiUwU/orre-spectacle/releases/download/shadow-stones-spectacle-preview.4/Shadow-Stones-Spectacle.zip) · [Get the full 11g builder](https://github.com/CharmiUwU/orre-spectacle/releases/download/11g-preview.2/Orre-11g-game-source-preview.zip) · [See the required game files](https://github.com/CharmiUwU/orre-spectacle/blob/11g-preview.2/docs/GAME.md#prepare-local-files)

## What you’ll encounter

Evice sends out Salamence at Realgam Tower. Lovrina has an Audino with Audinite at the Cipher Lab. Get a Snag Ball ready before they Mega Evolve. If you snag a Mega and win, the Pokémon returns to its base form with its stone. The original story, travel maps and cutscenes stay in place. Selected fights move to new stadiums.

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

### Mega Evolution in Preview 4

All 97 forms have a reveal for both normal and shiny models. The builder reads 45 motions from your Ultra Sun data and 52 matching motions from your Legends Z-A files. Three of the older Megas use their Z-A models. Alternate forms such as Charizard X and Y use separate entries. Primal Reversion and Battle Bond keep their own sequences.

### What plays in both games

| Feature | Colosseum and XD |
|---|---|
| Transformations | v5 Mega Evolution, Battle Bond and optional music, Dynamax and Gigantamax |
| Trainer sequences | 34 Z-Power dances, signature poses and the Dynamax throw on every battle trainer |
| Special moves | 52 Z-Move variants and 52 Max and G-Max move keys, including Max Guard |
| Ordinary moves | 514 animations for 494 moves, including charge, follow-up and alternate forms |
| Stadiums | 53 additional battlefields in the Mt. Battle rotation and selected trainer battles |

In Colosseum, try the first Mt. Battle trainer for **Battle Royal Dome**, reach battle 50 for **Hulbury Stadium**, or challenge Evice for **Wyndon Stadium**. The generated `colosseum-guide.txt` lists each stadium assignment. The game keeps each encounter’s teams, dialogue, rewards and music.

The new animations play whenever a trainer uses the corresponding battle mechanic. This includes opponents, alternate heroes and costumes. The story keeps its existing teams and trigger rules, so a trainer without a Z-Crystal or a Dynamax opportunity still fights normally.

The builder reads each trainer’s joint layout from your disc. Wes and Michael keep their original motion tracks. Other trainers use their own models, with wrist positions matched to the ball and partner animations. Independent props such as canes disappear while the hands are occupied. The pilot performs his own gestures in front of the parked machine.

Moves outside the 11g library use the original animation system. The two games have different camera positions, characters and encounter orders.

### Upgrading from an earlier preview

Keep your verified full 11g Preview 2 kit. Close the game, back up both private cards, and build the new campaign ZIP into an unused directory such as `../Shadow-Stones-4`. In Orre, change **Game repository** to the new path for the selected game, keep `shadow-stones` as the ref and select **Update game**. The card locations are unchanged. Keep your original build until the new one is working.

## 1. Prepare your games

Back up your cards and set up both US games in Orre. Use full revision 0 GameCube ISOs. You need Git, Node.js 22 or later, npm, Python 3.12, Xcode Command Line Tools, FFmpeg and vgmstream-cli. Downloads during setup require internet access. Gameplay runs offline.

The full build also needs your own **Ultra Sun, Battle Revolution (PAL), Sword, Scarlet, Legends Z-A and Legends Arceus** data. See the [input table](https://github.com/CharmiUwU/orre-spectacle/blob/11g-preview.2/docs/GAME.md#prepare-local-files) for exact folders, regions, base games and updates. Game files, executable builds, keys and music are excluded from the download.

Extract the full **11g Preview 2 gameplay ZIP** and follow [Prepare local files and Build](https://github.com/CharmiUwU/orre-spectacle/blob/11g-preview.2/docs/GAME.md#build) through the verify step. Keep the default selection of all modules. You can use the optional `theme` field in your input JSON to supply your own Battle Bond track. Stop after verification. Already have a verified full Preview 2 folder containing `Orre-11g.git` and `mods`? You can reuse it.

## 2. Build the two campaigns

Extract **Shadow-Stones-Spectacle.zip** next to the `Spectacle` folder. Open Terminal in the extracted folder containing `story-engine`, `campaign` and `SHA256SUMS`. Keep all four folders from the ZIP together, including `tools` and `builders`. Replace the two example ISO paths with your own. Reuse the `my-games.json` and `orre-cache` from the full 11g build. The campaign step needs the `usum`, `za-base` and `za` entries. Relative paths are read from the folder containing the JSON file. Use a new empty cache folder if you no longer have the first one. Allow about 3 GB of extra space for the local roster and temporary models, plus space for Orre’s compiler and cache.

```sh
shasum -a 256 -c SHA256SUMS
../orre-python/bin/python -I -B story-engine/build.py \
  --kit ../Spectacle \
  --inputs ../my-games.json \
  --work ../orre-cache \
  --colo "/Volumes/Games/Colosseum-USA.iso" \
  --xd "/Volumes/Games/XD-USA.iso" \
  --out ../Shadow-Stones
```

Choose an unused output folder outside Spectacle. The builder fetches the pinned Orre 0.7.1 story tools, reads your discs, generates trainer profiles, checks stadiums, trainer clips, move indices and compiled teams and creates two local Git repositories. It prints both absolute paths. Keep **both** the full Spectacle and Shadow-Stones folders where they are. Moving them changes the paths the game needs.

Keep `mega-roster.bin` beside the two generated repositories. Both games verify it before compiling. Open `mega-reveals.json` to see the source, form, motion name and frame count for each import. The original 11g roster stays in place.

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

All 97 forms were activated in an isolated story battle in each game. The checks followed each reveal from the first motion frame through the cry, final pose and return to idle. Recorded keyframes were reviewed for both games. Forms with camera adjustments were tested again after the changes. The checks included the female Meowstic and all three Tatsugiri variants, whose battle models can share a name in the portrait table.

The roster check compares both colours of every Mega against the full 11g kit. For 96 forms only the reveal slot changed in the action table. On the original kit, Dragalge also needed its physical attack, special attack and faint timings corrected. The other 560 form models and 15 roster sections matched byte for byte. Both colours were checked in the data. The battle tests did not repeat every fight with a shiny model.

Colosseum requests up to 32 MiB of extra mapped memory for very large model archives. If the normal heap runs out, a registered model can borrow one of two 16 MiB slots until the game releases the resource. This lets Mega Malamar load at full detail in the double battle used for testing.

The animation checks cover 74 models on the Colosseum disc and 140 on the XD disc. These counts overlap because XD also carries earlier models. Each model was checked with all 51 Z clip records, including signature cutaways, and all 450 trainer frames of the Dynamax throw. The checks verify wrist contact, finite joint transforms and restoration of the live pose and visibility. Separate renderer tests cycled through the models in both games.

Both game sources were resolved through Orre 0.7.1, built with its macOS build script and checked in isolated, directly selected encounters. The test parties and captures use controlled inputs. Colosseum checks included the 53 stadiums, Wes’s Z dance, Gigantamax entrances and attacks, and sample ordinary moves from every animation source in the pack. These checks cover sample fights, compiled data and switching the source back. Neither campaign has had a complete start-to-credits playthrough.
