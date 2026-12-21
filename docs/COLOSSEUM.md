# Colosseum stadium guide

The first 53 opponents on the story climb visit every added battlefield once. Battles 54–100 continue the rotation. Look for the full assignment list in the local `colosseum-guide.txt`, including the story bosses and competition teams.

[Install Shadow Stones • Spectacle Edition](../story-engine/README.md) · [Download Preview 4](https://github.com/CharmiUwU/orre-spectacle/releases/tag/shadow-stones-spectacle-preview.4)

Each strip follows the battle numbers from left to right. These are in-game captures from the Colosseum build. The arenas change while the original exploration areas remain in place.

## Battles 1–10

![Trainer introductions in battles 1 through 10](screenshots/Colosseum-Mt-Battle-01.jpg)

| Battle | Trainer | Stadium | Battle | Trainer | Stadium |
|---:|---|---|---:|---|---|
| 1 | Stum | Battle Royal Dome | 6 | Pera | Elite Four - Steel Room |
| 2 | Cyus | Turffield Stadium | 7 | Nevie | Elite Four - Rock Room |
| 3 | Mort | Battle Tree | 8 | Rinos | Elite Four - Ghost Room |
| 4 | Auro | Link Battle Gym | 9 | Anges | Elite Four - Flying Room |
| 5 | Lehan | Champion's Chamber | 10 | Vander | Indigo Plateau |

## Battles 11–20

![Trainer introductions in battles 11 through 20](screenshots/Colosseum-Mt-Battle-11.jpg)

| Battle | Trainer | Stadium | Battle | Trainer | Stadium |
|---:|---|---|---:|---|---|
| 11 | Gelvin | Spear Pillar | 16 | Eloos | Stow-on-Side Stadium |
| 12 | Pabe | Bell Tower | 17 | Metz | Ballonlea Stadium |
| 13 | Caden | Lumiose City | 18 | Roeck | Circhester Stadium |
| 14 | Lond | Dirt Battle Ground | 19 | Vona | Hammerlocke Stadium |
| 15 | Albac | Motostoke Stadium | 20 | Arth | Stow-on-Side Stadium - Ghost |

## Battles 21–30

![Trainer introductions in battles 21 through 30](screenshots/Colosseum-Mt-Battle-21.jpg)

| Battle | Trainer | Stadium | Battle | Trainer | Stadium |
|---:|---|---|---:|---|---|
| 21 | Gris | Circhester Stadium - Ice | 26 | Loden | Rose Tower Lift |
| 22 | Desla | Wyndon Stadium | 27 | Taryn | Naranja Academy Court |
| 23 | Eisen | Link Battle Stadium | 28 | Solek | Blueberry Academy Court |
| 24 | Bedro | Wyndon Link Stadium | 29 | Wina | Glass Hall |
| 25 | Grel | Battle Tower | 30 | Renson | Treasure Eatery |

## Battles 31–40

![Trainer introductions in battles 31 through 40](screenshots/Colosseum-Mt-Battle-31.jpg)

| Battle | Trainer | Stadium | Battle | Trainer | Stadium |
|---:|---|---|---:|---|---|
| 31 | Malla | Cabo Poco Beach Court | 36 | Diek | Fenced Battle Court |
| 32 | Herton | Mesagoza Battle Court | 37 | Warl | Prism Tower Battle Court |
| 33 | Higson | Mesagoza Plaza Court | 38 | Rone | Gateway Colosseum |
| 34 | Allaw | Mesagoza Festival Plaza | 39 | Neira | Main Street Colosseum |
| 35 | Delot | Bandstand Square | 40 | Trinch | Waterfall Colosseum |

## Battles 41–50

![Trainer introductions in battles 41 through 50](screenshots/Colosseum-Mt-Battle-41.jpg)

| Battle | Trainer | Stadium | Battle | Trainer | Stadium |
|---:|---|---|---:|---|---|
| 41 | Vogi | Neon Colosseum | 46 | Toli | Sunset Colosseum |
| 42 | Terl | Crystal Colosseum | 47 | Ropel | Stargazer Colosseum |
| 43 | Sowa | Sunny Park Colosseum | 48 | Vesey | Lagoon Colosseum |
| 44 | Yudan | Magma Colosseum | 49 | Kinson | Grass Battle Ground |
| 45 | Magro | Courtyard Colosseum | 50 | Zentin | Hulbury Stadium |

## Battles 51–53

![Trainer introductions in battles 51 through 53](screenshots/Colosseum-Mt-Battle-51.jpg)

| Battle | Trainer | Stadium |
|---:|---|---|
| 51 | Leine | Rooftop Battle Ground |
| 52 | Laton | Plaza Battle Ground |
| 53 | Besol | Green Stone Battle Ground |

## Trainer animations in Preview 3

| Colosseum · Vesey | XD · Lesk |
|:---:|:---:|
| ![Vesey performs Decidueye’s Z dance](screenshots/Colosseum-Vesey.jpg) | ![Lesk performs the Electric-type Z dance](screenshots/XD-Lesk.jpg) |

These captures show the opponents choosing their own moves in controlled battles. Liqui and Vesey completed signature Z-Moves in Colosseum. Lesk completed an Electric-type Z-Move in XD. Zentin and Cail both threw the Dynamax Ball. May and Red each completed Catastropika with Pikachu, including the catch and release.

The renderer checks cycled through 74 trainer models from Colosseum and 140 from XD. XD includes earlier models, so these counts overlap. The largest hierarchy has 142 joints. The separate [pose regression test](../story-engine/tests/trainers.c) checked all 51 Z clip records and all 450 frames of the Dynamax throw against every model in each game. Across both builds it checked 2,627,920 poses and 22,256 draw calls for restoration of joint matrices and visibility.

## What we tested

The Preview 3 ZIP was unpacked into a new directory and verified against its manifest. The original Orre Launcher 0.7.1 source resolver accepted the generated repositories, selected the expected decomp revisions and resolved the stock configuration on rollback. Both games built with the launcher’s macOS build script using cached dependencies. The encounters ran headlessly on Apple silicon with private test profiles and controlled inputs. The table includes the stadium and move checks from Preview 2. Preview 3 repeated the builds and campaign checks and focused on trainer animations.

| Check | Observed result |
|---|---|
| Campaign data | Colosseum compiled 1,831 edits and XD compiled 909. Neither skipped any edits. |
| Stadium rotation | All 53 distinct stages rendered in separate Colosseum encounters. The first encounter was also played to victory and returned to the test menu. |
| Z-Moves | Wes performed all 18 elemental dances and joined Pikachu for Catastropika. The signature sequence reached all 770 buildup frames and all 722 attack frames. |
| Dynamax | Wes charged and threw the ball. Max Guard, Max Starfall, G-Max Fireball and Max Knuckle ran in battle. Cinderace returned to normal after three turns. |
| Ordinary attacks | Close Combat, Moonblast, Chatter, Bouncy Bubble, Dire Claw, Ivy Cudgel and Nihil Light sampled all five source groups. Shadow Force used separate charge and strike clips. Twin Beam played its second hit. |
| Other features | Evice’s Salamence Mega Evolved. Battle Bond started the custom theme after a knockout and stopped it when Greninja fainted. XD loaded Hulbury Stadium and played Max Knuckle. |
| Preview 3 trainers | The Colosseum build now supports all 74 trainer models. May performed Catastropika and an opposing Mt. Battle trainer threw the Dynamax Ball. XD checks included Red’s dance and an opposing trainer’s throw. |
| Preview 4 Mega reveals | Checked the new animation in all 194 normal and shiny Mega models. In battle, Salamence, Lucario Z and Raichu X each played their own motion once, then returned to idle. |
| Library integrity | Checks covered all 514 ordinary animation rows, 52 Max keys, 52 Z attack variants, 34 dances, 114 Z and shared effects records, both source rigs, 51 trainer clips and the 53 stadium archives. Damaged test copies of four tables were rejected. |

The captures use handpicked test teams. The checks cover the entire animation index and a sample of in-game move combinations. Full playthroughs, every Pokémon and move pairing, and hardware outside the supported Mac configuration remain untested.
