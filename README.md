![Shadow Stones • Story mods for Pokémon Colosseum and Pokémon XD](shadow-stones.svg)

# Shadow Stones

Miror B. has room for one more Pokémon on his rain team. Save a Snag Ball for it.

**Two single-player campaigns for the [original Orre Launcher 0.7.1](https://github.com/chasem-dev/orre-launcher/releases/tag/v0.7.1).** Meet later-generation Pokémon on the road through Orre, take on Mega Evolution in boss battles and snag Shadow Pokémon holding their matching Mega Stones.

[**Download the mod builder**](https://github.com/CharmiUwU/orre-spectacle/releases/download/shadow-stones-preview.2/Orre-Shadow-Stones.zip) · [Release notes and checksum](https://github.com/CharmiUwU/orre-spectacle/releases/tag/shadow-stones-preview.2) · [Other Orre mods](https://github.com/CharmiUwU/orre-spectacle/tree/main)

| What changes | Colosseum | XD • Gale of Darkness |
|:--|--:|--:|
| Story trainer records edited | 489 / 492 | 219 / 232 |
| Mt. Battle and other competition records edited | 296 / 296 | 167 / 168 |
| Different later-generation species in the rotation | 359 | 325 |
| Shadow Pokémon with a Mega Stone | 10 | 11 |
| Original Shadow Pokémon retained | 48 / 48 | 83 / 83 |

## Meet your rivals again

| Colosseum · Outskirt Stand | Colosseum · Realgam Tower |
|:--|:--|
| ![Willie sends out a Starly beside his Zigzagoon](https://raw.githubusercontent.com/CharmiUwU/orre-spectacle/main/docs/screenshots/Story-Starly.jpg) | ![Mienshao takes the field for Evice](https://raw.githubusercontent.com/CharmiUwU/orre-spectacle/main/docs/screenshots/Story-Mienshao.jpg) |

Willie still has a Zigzagoon outside the Outskirt Stand. Watch the bird in his other slot when you meet again. On the road from Agate Village to the Shadow Pokémon Lab, Skrub brings back the same two partners at new stages of their evolution.

| XD · A Shadow at the Cipher Lab | XD · Mega Evolution |
|:--|:--|
| ![Audino surrounded by the purple Shadow aura](https://raw.githubusercontent.com/CharmiUwU/orre-spectacle/main/docs/screenshots/Story-Audino.jpg) | ![Lovrina’s Audino Mega Evolves during the fight](https://raw.githubusercontent.com/CharmiUwU/orre-spectacle/main/docs/screenshots/Story-Mega-Audino.jpg) |

In XD, each of Cipher’s six brothers now trains his own family of Pokémon. Look for Shinx, Luxio and Luxray on Yellosix’s team. At the lab, Lovrina brings a tiny flower Pokémon alongside her first stone holder. That flower has grown by the time you reach Citadark Isle.

**Preview 2** links all 96 Colosseum and 15 XD pairs of trainer records for battles before and after a snag. The surviving partners keep their species even when the game shifts the party slots. The trainer can still use the original substitute for the Pokémon you already caught. Added Shadows do not give out a second stone on the alternate route.

The rotation mixes newer species with familiar partners, keeps trainers at their original levels and leaves legendary species, scripted encounters and signature Pokémon in place. Counts refer to the trainer records exposed by the Story editor. Some trainers appear more than once or share a party. Unused records are excluded.

**How a snag works** · A boss can Mega Evolve when its Pokémon gets a turn to attack. In XD, win the battle to receive what you snagged. The **SNAG** icon tracks the catch until the fight ends. You receive the base Pokémon with the stone in its held-item slot. Mega Evolution lasts for the battle. The stone does not appear as a second bag reward. In XD, two existing Shadows gain stones and nine new ones join the hunt. Colosseum adds ten.

> **Use the stock game source and a fresh save.** Shadow Stones and the 11g XD game source are separate ways to play. If you used 11g, back up your saves, choose **Settings → Game source → Use this release's** and update the game before importing. Keep a separate save for each setup. These mods use Orre's own Story editor. There is no custom game executable or battle service to run.

## 1 · Build from your games

You need [Node.js 22.12 or newer](https://nodejs.org/), [Git](https://git-scm.com/downloads), internet access to fetch the pinned Story editor source and your own unmodified US GameCube discs in full-size ISO format. The builder reads your discs locally. It does not upload them, modify them or install a launcher.

| Build | Disc images required |
|:--|:--|
| Colosseum | Colosseum **GC6E01** |
| XD or both | Colosseum **GC6E01** for the generation tables and XD **GXXE01** for its trainers |

Both images should be revision 0 and 1,459,978,240 bytes each. For the new Pokémon to appear in 3D, also prepare a compatible decrypted 3DS Pokémon game for Orre's model importer.

**Mac** · Extract the ZIP into a writable folder, then open **Build Shadow Stones.command**. Choose one game or both. Drag each requested ISO into Terminal and press Return. Choose an output folder or press Return to use the current folder. If macOS blocks the shortcut, open Terminal in the extracted folder and run `node build.cjs`.

**Terminal** · From the extracted folder, run the command for your games. Replace the example filenames with your own paths.

```sh
node build.cjs --colo "Colosseum.iso"
node build.cjs --game xd --colo "Colosseum.iso" --xd "XD.iso"
node build.cjs --colo "Colosseum.iso" --xd "XD.iso" --test
```

Each run creates a new **Shadow Stones** folder. The JSON files inside are ready to import. Open the **Snag guide** HTML file in the same folder to reveal one encounter at a time. It works offline, reads no save data and shows the location, trainer, party slot, level, stone and a hint. The editor slot can differ from the order trainers send out their Pokémon. The text list reveals all targets at once.

Already playing Preview 1? Keep that save with its current version. Import Preview 2 separately, select **Orre • Shadow Stones 2** and start a fresh save. The game does not rewrite Pokémon already caught.

## 2 · Set up Orre

1. Back up your saves. Open the original launcher, select the game and update its stock game build. Choose a fresh save slot.
2. In **Settings → Later generations**, set **Battle rules** to **Sun and Moon (Gen 7)**. Enable **Generation 4 Pokémon**, **Generation 5 and 6 Pokémon** and **Generation 7 Pokémon**. Keep **Mega Evolution** and the Gen 6 type chart enabled.
3. In **Pokémon models**, choose your own supported decrypted 3DS Pokémon ROM and use **Make now**. Select 3DS models for the appropriate ranges. Missing models can appear as Substitute dolls or display the base form.
4. Leave the randomizer, difficulty overrides, More Shadow Pokémon and other team changes off. Use single-player mode. Online co-op uses the original teams.
5. Open **Story editor → Import** and select the file for that game. Choose **Orre • Shadow Stones 2**, turn on **Play with this version** and start a new game. To play the other campaign, switch games and import its own file.

| Game | Import this file | First check in the Story editor |
|:--|:--|:--|
| Colosseum | `Shadow-Stones.colosseum-edits.json` | Look for Starly on Willie's first team |
| XD | `Shadow-Stones.xd-edits.json` | Look for Audino holding Audinite on Lovrina's first team |

If Orre reports **any skipped edits**, stop before saving. Recheck the game source, game update and generation settings. An existing save can have extra Shadow IDs assigned elsewhere. Avoid changing versions mid-run. Extra Shadows may lack the original game's scripted rematches, so save before major fights.

To return to the original game, turn off **Play with this version** and load your pre-mod backup or a separate save. Disabling the version does not remove caught Pokémon or later-generation items from a save.

## Preview checks

Every build imports its output through [Orre's 0.7.1 editor](https://github.com/chasem-dev/orre-launcher/blob/7cae8a12066973bf1945e0bd88761e4ed4e29b03/src/story-edits.js), compiles the edits and checks the actual Pokémon, level, move, Shadow and held-item fields. `--test` also repeats the build and rejects deliberately broken versions.

The US disc builds passed with zero skipped entries. All 21 Shadow and item definitions match the versions checked with the native Story reader, Mega eligibility and capture functions using simulated party and PC storage. In isolated game builds, we loaded Willie and Evice in Colosseum and both Lovrina encounters in XD. We saw Starly, Mienshao, Flabébé and Florges enter battle and saw Shadow Salamence, Audino and Gardevoir Mega Evolve. The screenshots come from these tests. We used the port’s test controls to enter the fights directly, set the player’s party and supply balls.

In XD the battle message can use the Mega name twice during the transformation. The form change still works.

Full playthroughs, model rendering in every fight and save/reload after each capture remain unverified. Tested on Apple silicon. Other platforms have not been tested.

An independent fan mod built for [Orre Launcher](https://github.com/chasem-dev/orre-launcher). The download contains the mod code, artwork and instructions. Bring your own games.
