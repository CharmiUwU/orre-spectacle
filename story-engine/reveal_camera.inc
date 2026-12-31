        /* Extra room for poses that extend beyond the standing silhouette.
         * Move the eye along the sightline so the subject stays centred,
         * retaining the original camera keys and the timing of the break. */
        if (f >= 182) {
            const s32 form = colo_megafx_sil(4, 0, 0);
            const f32 reveal = mfx_ramp(f, 182, 216);
            const f32 hold = mfx_ramp(f, r->mark_from, r->mark_from + 20);
            f32 close = 0.0f, wide = 0.0f, lower = 0.0f, up = 0.0f;
            switch (form) {
                case 18 * 256 + 1:  /* Pidgeot unfolds its wings while rising. */
                    close = 0.19f; wide = 0.09f; break;
                case 80 * 256 + 1:  /* Slowbro jumps out of the shell. */
                    close = 0.27f; wide = 0.22f * (1.0f - mfx_ramp(f, 310, 350)); break;
                case 94 * 256 + 1:  /* Gengar's extended hands drop below its feet. */
                    close = 0.36f; wide = 0.17f; lower = 0.048f; break;
                case 302 * 256 + 1: { /* See around Sableye's raised gem. */
                    const f32 swing = mfx_ramp(f, 231, 309);
                    e[0] += (e[2] - a[2]) * 0.64f * swing;
                    wide = 0.24f * (1.0f - mfx_ramp(f, 303, 333));
                    break;
                }
                case 658 * 256 + 3: /* Greninja and the shuriken. */
                    close = 0.16f; break;
                /* A tall crest can be much higher than the model's centre. */
                case 9 * 256 + 1:   /* Blastoise */
                case 127 * 256 + 1: /* Pinsir */
                case 306 * 256 + 1: /* Aggron */
                case 323 * 256 + 1: /* Camerupt */
                    close = 0.32f; up = 0.072f; break;
                case 26 * 256 + 3:  /* Raichu Y needs tail clearance at 4:3. */
                    close = 0.36f; up = 0.064f; wide = 0.23f; break;
                case 26 * 256 + 2:  /* Raichu X */
                case 121 * 256 + 1: /* Starmie */
                case 214 * 256 + 1: /* Heracross */
                case 260 * 256 + 1: /* Swampert */
                case 282 * 256 + 1: /* Gardevoir */
                    close = 0.36f; up = 0.064f; break;
                case 254 * 256 + 1: /* Sceptile's tail extends sideways. */
                case 373 * 256 + 1: /* Salamence rears up and spreads its wings. */
                    close = 0.31f; break;
                case 227 * 256 + 1: /* Skarmory opens both wings on the ascent. */
                    close = 0.47f; up = 0.047f; break;
                case 310 * 256 + 1: /* Manectric */
                    close = 1.07f; up = 0.19f; break;
                case 362 * 256 + 1: /* Glalie rises as it opens its jaws. */
                    close = 0.35f; up = 0.20f * mfx_ramp(f, 216, 240); break;
                case 376 * 256 + 1: /* Metagross extends all four claws. */
                    close = 0.11f; wide = 0.34f; break;
                case 380 * 256 + 1: /* Latias rolls towards the camera. */
                case 381 * 256 + 1: /* Latios rolls in the opposite direction. */
                    close = 0.21f + (form == 380 * 256 + 1 ? 0.90f : 0.51f)
                          * (1.0f - mfx_ramp(f, 233, 262));
                    up = 0.11f * mfx_ramp(f, 215, 226) * (1.0f - mfx_ramp(f, 233, 244));
                    break;
                case 398 * 256 + 1: /* Staraptor */
                    close = 0.46f; up = 0.15f * mfx_ramp(f, 221, 246); wide = 0.11f; break;
                case 428 * 256 + 1: /* Keep Lopunny's ears and landing together. */
                    close = 0.30f; up = 0.04f; wide = 0.60f; break;
                case 460 * 256 + 1: /* Abomasnow leans into the shot. */
                    close = 0.50f; up = 0.052f; break;
                case 478 * 256 + 1: /* Froslass raises its head as the ice breaks. */
                    close = 0.29f; up = 0.059f; break;
                case 485 * 256 + 1: /* Heatran braces all four feet. */
                    close = 0.29f; break;
                case 691 * 256 + 1: /* Dragalge hovers above the break. */
                    close = 0.32f; up = 0.095f; break;
                /* Keep tall headpieces visible through the first camera sweep. */
                case 500 * 256 + 1: /* Emboar */
                case 531 * 256 + 1: /* Audino */
                case 560 * 256 + 1: /* Scrafty */
                case 609 * 256 + 1: /* Chandelure */
                case 687 * 256 + 1: /* Malamar */
                    close = 0.36f; up = 0.058f; break;
                case 530 * 256 + 1: /* Excadrill opens its drills. */
                    close = 1.05f + 0.57f * mfx_ramp(f, 229, 253);
                    up = 0.085f; break;
                case 545 * 256 + 1: /* Scolipede's horn and upright posture. */
                    close = 0.65f; up = 0.18f; break;
                case 604 * 256 + 1: /* Eelektross spreads both arms. */
                case 670 * 256 + 6: /* Floette lifts the flower above its body. */
                case 970 * 256 + 1: /* Glimmora extends every petal. */
                    close = 0.48f; break;
                case 491 * 256 + 1: /* Darkrai spreads its shadows. */
                    close = 0.47f; wide = 0.13f; break;
                case 655 * 256 + 1:  /* Delphox stretches over its wand. */
                    close = 0.40f; break;
                case 652 * 256 + 1:  /* Keep the shell on Chesnaught visible. */
                    close = 0.30f; break;
                case 701 * 256 + 1:  /* Hawlucha raises both wings. */
                    close = 0.36f; break;
                case 768 * 256 + 1:  /* Golisopod opens its forearms. */
                    close = 0.32f; break;
                case 740 * 256 + 1:  /* Crabominable swings its claws outward. */
                    close = 0.42f; wide = 0.19f; break;
                case 780 * 256 + 1:  /* Drampa extends its neck. */
                    close = 0.39f; up = 0.095f; break;
                case 870 * 256 + 1:  /* Falinks spreads out around the lead. */
                    close = 0.39f; break;
                default: break;
            }
            const f32 pull = close * reveal * (1.0f - hold) + wide * hold;
            if (up > 0.0f) {
                const f32 height = up * (e[2] - a[2]) * reveal * (1.0f - hold);
                e[1] += height; a[1] += height;
            }
            if (lower > 0.0f) {
                const f32 down = lower * (e[2] - a[2]) * hold;
                e[1] -= down; a[1] -= down;
            }
            if (pull > 0.0f) for (i = 0; i < 3; i++) e[i] += (e[i] - a[i]) * pull;
        }
