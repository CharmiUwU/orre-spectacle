/* Ordinary moves share the Max player, but not its custom shader bank.
 * Match the effect archive as well as the emitter. This keeps shared
 * names such as 'smoke' and 'glow' local to the intended material.
 * The unused third coordinate holds untransformed UVs on quads and
 * the primary model UV on a projected decal. Its mask is independent of
 * any UV drift, rotation or animation in the supplied image. */
enum { DXO_EDGE = 1, DXO_RADIAL = 2, DXO_ATLAS = 4, DXO_CLOUD = 8, DXO_COLUMN = 16, DXO_BEAM = 32,
       DXO_SKY = 64, DXO_CONTACT = 128, DXO_DECAL = 256, DXO_RIM = 512, DXO_HALO = 1024, DXO_MIST = 2048,
       DXO_FOREGROUND = 4096, DXO_GROUND_FADE = 8192 };
static u32 dxo_flags;
static f32 dxo_opacity;

enum { DXO_AURA = 16384 };

static void dxo_select(u8* name, u8* r, u8* tex[3])
{
    u32 flags = 0;
    f32 opacity = 1.0f;
    dxo_flags = 0;
    dxo_opacity = opacity;
    if (!dx_page || name[0] != 'e' || name[1] != 'w') return;
    if (name[2] == '0') {
        if (dx_prefix(name, "ew0840_at_aura") && dx_prefix(r, "wind") && !r[4]) {
            /* Esper Wing. The four cloud masks are in slot zero. The
             * distortion path skips them, exposing the square light ramp.
             * Multiply the chosen cloud into the ramp and moving noise. */
            flags = DXO_ATLAS;
        } else if (dx_prefix(name, "ew0840_df_hit") && dx_prefix(r, "light") && !r[5]) {
            /* The pink light intersects the floor on all three strikes.
             * Keep its full projected halo around the contact point.
             * The feather and slash effects retain their scene depth. */
            flags = DXO_CONTACT;
            opacity = 0.68f;
        } else if (dx_prefix(name, "ew0881_flash") && !name[12] && !tex[2] &&
                   ((dx_prefix(r, "smoke") && !r[5]) || (dx_prefix(r, "smoke_Copy1") && !r[11]))) {
            /* Chilly Reception. Fade the pastel clouds at the ground.
             * Preserve scene depth behind the user and leave snow alone. */
            flags = DXO_EDGE | DXO_GROUND_FADE;
        } else if (dx_prefix(name, "ew0887_charge") && dx_prefix(r, "base0")) {
            /* Hyper Drill. Keep the two cores together above the ground
             * while the drill and spinning wind still intersect in 3D. */
            flags = DXO_CONTACT;
            opacity = 0.74f;
        } else if (dx_prefix(name, "ew0838_df_hit") && dx_prefix(r, "flash") && !r[5]) {
            /* Headlong Rush. The ground cuts a horizontal edge across
             * the light, while the dust and rocks must stay in depth. */
            flags = DXO_CONTACT;
            opacity = 0.60f;
        } else if (dx_prefix(name, "ew0838_charge") && !name[13] && dx_prefix(r, "frash_loop_")) {
            /* Headlong Rush. The launch glow is a separate pair of
             * billboards from the flash on the receiving side. */
            flags = DXO_CONTACT;
            opacity = 0.55f;
        } else if (dx_prefix(name, "ew0850_start") && !name[12] &&
                   (dx_prefix(r, "ring") || dx_prefix(r, "core") || dx_prefix(r, "flash"))) {
            /* Take Heart. Keep the six ring centres and their children
             * together when the two lowest circles meet the ground. */
            flags = DXO_CONTACT;
            opacity = 0.76f;
        } else if (dx_prefix(name, "ew0850_impact") && !name[13] &&
                   (dx_prefix(r, "base_00") || dx_prefix(r, "base_01")) && !r[7]) {
            /* Take Heart. The second pulse is a pair of camera-facing
             * disks. Clear their lower arcs while keeping the caster
             * legible through the overlapping centres. */
            flags = DXO_CONTACT;
            opacity = 0.68f;
        } else if (dx_prefix(name, "ew0917_head_hit") &&
                   (dx_prefix(r, "bk_0") || dx_prefix(r, "smoke"))) {
            /* Psychic Noise. The subtractive halo and the layered smoke
             * share a point near the target. Keep both clear of the floor. */
            flags = DXO_CONTACT;
            opacity = dx_prefix(r, "bk_01") ? 0.43f : 0.62f;
        } else if (dx_prefix(name, "ew0898_drive00") && !name[14] &&
                   dx_prefix(r, "water_center_01") && !r[15]) {
            /* Noxious Torque. Distortion would skip the only texture,
             * a strip of eight purple spray cells, and draw solid quads. */
            flags = DXO_ATLAS | DXO_EDGE;
        } else if ((dx_prefix(name, "ew0896_attack00") || dx_prefix(name, "ew0897_attack00") ||
                    dx_prefix(name, "ew0898_attack00") || dx_prefix(name, "ew0899_attack00") ||
                    dx_prefix(name, "ew0900_attack00")) && !name[15]) {
            /* Three overlapping Torque shock bursts from +57, +67
             * and +77. Mask the atlas rims and draw a single light
             * pass, leaving the debris and stars at full brightness. */
            if (dx_prefix(r, "shock_0")) {
                flags = DXO_RADIAL | DXO_BEAM;
                opacity = dx_prefix(r, "shock_02") ? 0.29f : 0.47f;
            } else if (dx_prefix(r, "smoke00") && !r[7]) {
                /* Noxious Torque layers 15 violet puffs per tick. */
                opacity = 0.23f;
            } else if (dx_prefix(r, "flash_00") && !r[8]) {
                flags = DXO_BEAM;
                opacity = 0.48f;
            }
        } else if (dx_prefix(name, "ew0889_charge") && !name[13] && dx_prefix(r, "fire02")) {
            /* Rage Fist. The eight-frame streak is the ONLY sampler.
             * The distortion path would skip it and draw a solid bar. */
            flags = DXO_ATLAS | DXO_EDGE;
        } else if (dx_prefix(name, "ew0889_charge_ground") && dx_prefix(r, "fire_ground")) {
            /* Keep these small, ground-centred puffs clear of the floor
             * without changing the depth of the surrounding smoke. */
            flags = DXO_CONTACT;
            opacity = 0.76f;
        } else if (dx_prefix(name, "ew0873_angry")) {
            /* The two steam plumes share this material across all forms.
             * Preserve the jets and taper the scrolling smoke cells. */
            if (dx_prefix(r + 1, "smoke") || dx_prefix(r + 1, "lineSmk")) flags = DXO_EDGE;
        } else if (dx_prefix(name, "ew0873_charge") && dx_prefix(r, "glow") && !r[4]) {
            /* White custom input 4 expects a radial contribution. */
            flags = DXO_RADIAL;
        } else if (dx_prefix(name, "ew0855_charge") && !name[13] &&
                   ((dx_prefix(r, "flash_base") && !r[10]) || (dx_prefix(r, "ring_00") && !r[7]) ||
                    (dx_prefix(r, "flash_02") && !r[8]) || (dx_prefix(r, "light_add") && !r[9]))) {
            /* Lumina Crash. The expanding flash, rim and rays all meet
             * the floor at +64. Keep the earlier charge and decal in depth. */
            flags = DXO_CONTACT;
        } else if (dx_prefix(name, "ew0854_start") && dx_prefix(r, "decal_")) {
            /* Last Respects. Project all three animated layers through
             * the same soft footprint in the 0..1 UV of the floor face. */
            flags = DXO_RADIAL | DXO_DECAL;
        } else if (dx_prefix(name, "ew0874_bullet") || dx_prefix(name, "ew0874_flash")) {
            /* Make It Rain. The overlapping gold lights end on the same
             * floor row. Pull only the light quads forward. Soften the
             * ends of the white trails without moving the coins. */
            if (dx_prefix(r, "glow") || dx_prefix(r, "light01") || dx_prefix(r, "ring_2")) {
                flags = DXO_CONTACT;
                opacity = dx_prefix(r, "ring_2") ? 0.84f : 0.58f;
            } else if (dx_prefix(r, "bullet") && !r[6]) {
                flags = DXO_EDGE;
                opacity = 0.64f;
            }
        } else if (dx_prefix(name, "ew0879_loop")) {
            /* Electro Drift. A camera-facing glow centred on the ground
             * would have its lower half hidden by the floor. Keep its
             * projected footprint, moving only the light lobes forward. */
            if (dx_prefix(r, "glow") || dx_prefix(r, "mark01")) {
                flags = DXO_CONTACT;
                opacity = 0.57f;
            } else if (dx_prefix(r, "main_sabu")) opacity = 0.70f;
        } else if (dx_prefix(r, "glow") && !r[4] &&
                   (dx_prefix(name, "ew0904_slash_") || dx_prefix(name, "ew0904_hit_"))) {
            /* Ivy Cudgel. The floor clips the halo on the swing and
             * again under the debris. Keep the prop and debris in depth. */
            flags = DXO_CONTACT;
            opacity = 0.60f;
        } else if ((dx_prefix(name, "ew0831_tornado") || dx_prefix(name, "ew0846_tornado") ||
                    dx_prefix(name, "ew0847_tornado") || dx_prefix(name, "ew0848_tornado")) &&
                   !name[14] && (dx_prefix(r, "hit_oya") || dx_prefix(r, "hit_back"))) {
            /* At +186 the storm's last star and its halo straddle the
             * floor. Keep the actual tornado and orbiting debris in depth. */
            flags = DXO_CONTACT;
            opacity = dx_prefix(r, "hit_back") ? 0.60f : 0.90f;
        } else if (dx_prefix(name, "ew0906_poke_only_2_bom") && dx_prefix(r, "smoke")) {
            /* The middle image is an RG displacement map. Use its alpha
             * only, preserving the keyed violet and cyan cloud colours. */
            flags = DXO_CLOUD;
            opacity = 0.47f;
        }
    } else if (name[2] == '3') {
        /* Roost's green light and ring cut off along a straight line
         * at the feet. Keep the feather and sparkle layers in place. */
        if (dx_prefix(name, "ew355_at_heal") && !name[13] &&
            (dx_prefix(r, "base") || dx_prefix(r, "flash01") || dx_prefix(r, "ring_big"))) {
            flags = DXO_CONTACT;
            if (!dx_prefix(r, "ring_big")) opacity = 0.58f;
        }
        if (dx_prefix(name, "ew369_jump") && dx_prefix(r, "smoke")) opacity = 0.53f;
        if (dx_prefix(name, "ew389_concentrated") && dx_prefix(r, "line_")) {
            flags = DXO_EDGE;
            opacity = 0.70f;
        }
        /* Power Trick. The closing burst doubles the size of both
         * rings and the cyan glow. Keep the small centre and the
         * travelling orbs at their original depth. */
        if (dx_prefix(name, "ew379_df_hitend01") && !name[17] &&
            ((dx_prefix(r, "ring_impact") && !r[11]) ||
             (dx_prefix(r, "flash_ring") && !r[10]) ||
             (dx_prefix(r, "glow") && !r[4]))) {
            flags = DXO_CONTACT;
        }
        /* Flare Blitz. Both halves of the dash run at ground level.
         * Keep the flame layers and the curved muzzle mesh together.
         * The charge, sparks and impact use their own depth. */
        if (dx_prefix(name, "ew394_bullet") && !name[12] &&
            ((dx_prefix(r, "fire_stripe") && !r[11]) ||
             (dx_prefix(r, "core") && !r[4]) ||
             (dx_prefix(r, "line_under") && !r[10]) ||
             (dx_prefix(r, "muzzle") && !r[6]))) {
            flags = DXO_CONTACT;
        }
        if (dx_prefix(name, "ew396_bullet_charge") && dx_prefix(r, "toge")) {
            flags = DXO_RADIAL;
            opacity = 0.71f;
        } else if (dx_prefix(name, "ew396_bullet_charge") && !name[19] &&
                   dx_prefix(r, "glow") && !r[4]) {
            /* Aura Sphere. Three subtractive sprites overlap at the
             * caster. Clamp their summed alpha and share one halo's
             * strength across them as they clear the floor. */
            flags = DXO_CONTACT | DXO_HALO;
            opacity = 1.0f / 3.0f;
        }
    } else if (name[2] == '4') {
        if (dx_prefix(name, "ew410_distLine") && !name[14] &&
            dx_prefix(r, "speedline_black") && !r[15]) {
            /* Vacuum Wave. Taper only the stacked dark speed lines. */
            flags = DXO_EDGE;
        } else if (dx_prefix(name, "ew413_bird_in") && !name[13] &&
                   dx_prefix(r, "glow") && !r[4]) {
            /* Brave Bird. The launch glow meets the floor in a straight
             * line. Leave the bird mesh, sparks and fire at scene depth. */
            flags = DXO_CONTACT;
            opacity = 0.8f;
        } else if (dx_prefix(name, "ew417_at_smoke01") && dx_prefix(r, "smoke01")) {
            flags = DXO_RADIAL;
        } else if (dx_prefix(name, "ew441_bullet") && !name[12] &&
                   dx_prefix(r, "fire_core") && !r[9]) {
            /* Gunk Shot subtracts noise from a transparent atlas. Clamp
             * negative alpha before it wraps into a bright square. */
            flags = DXO_HALO;
        } else if (dx_prefix(name, "ew454_bullet") && !name[12]) {
            /* Attack Order. Five overlapping launch lights sit at the
             * caster's feet. Clear the floor while keeping the swarm
             * and the moving streaks at their original depth. */
            const int core = (dx_prefix(r, "core") && !r[4]) ||
                             (dx_prefix(r, "core_s") && !r[6]) ||
                             (dx_prefix(r, "core_cross") && !r[10]);
            if (core || (dx_prefix(r, "glow_BG") && !r[7]) ||
                        (dx_prefix(r, "flash_ring") && !r[10])) {
                flags = DXO_CONTACT;
                opacity = core ? 0.38f : 0.56f;
            }
        } else if (dx_prefix(name, "ew457_df_hitend")) {
            /* The impact emits eight plumes at once over the shorter flash. */
            if (dx_prefix(r, "hit_end_smoke")) opacity = 0.22f;
            if (dx_prefix(r, "bom01_nor")) opacity = 0.13f;
            if (dx_prefix(r, "bom01_add")) opacity = 0.54f;
        } else if (dx_prefix(name, "ew474_beam") && dx_prefix(r, "beam_")) {
            flags = DXO_EDGE;
            opacity = 0.29f;
        } else if (dx_prefix(name, "ew483_light") && !name[11] &&
                   ((dx_prefix(r, "glow_base") && !r[9]) || (dx_prefix(r, "flash") && !r[5]))) {
            /* Quiver Dance. Both upright lights have a bright bottom edge.
             * Taper their quads while leaving the floor disc and arcs alone. */
            flags = DXO_EDGE;
        } else if (dx_prefix(name, "ew493_df_hit") && dx_prefix(r, "ring01_")) {
            /* The last pulse rotates while its source UVs zoom into
             * the white centre. Taper in stable, full-quad coordinates. */
            flags = DXO_RADIAL;
            opacity = 0.79f;
        }
    } else if (name[2] == '5') {
        if (dx_prefix(name, "ew581_0_at_start01")) {
            flags = DXO_MIST;
        } else if (dx_prefix(name, "ew567_bg_01") &&
            (dx_prefix(r, "pumpkin_glow") || (dx_prefix(r, "grow01") && !r[6]))) {
            /* Trick-or-Treat. These halos add two alpha maps and can wrap
             * above unity. Taper them independently of the scrolling UVs. */
            flags = DXO_RADIAL | DXO_HALO;
        } else if (dx_prefix(name, "ew567_bg_02") && dx_prefix(r, "color")) {
            /* The orange dome crosses the victim on the reverse shot. */
            opacity = 0.55f;
        } else if (dx_prefix(name, "ew550_df_hit01") && !name[14] &&
                   dx_prefix(r, "glow_impact") && !r[11]) {
            /* Bolt Strike mirrors the flash across its width. Taper
             * the bright lower edge at the base of the impact. */
            flags = DXO_EDGE;
        } else if (dx_prefix(name, "ew595_hit") && !name[9] &&
                   dx_prefix(r, "hit") && !r[3]) {
            /* Mystical Fire. The impact atlas is transparent at its
             * border. Clamp the noise subtraction before alpha wraps. */
            flags = DXO_HALO;
        } else if ((dx_prefix(name, "ew596_at_toge") && dx_prefix(r, "glow_sub")) ||
                   (dx_prefix(name, "ew596_at_start") && dx_prefix(r, "glow"))) {
            /* Spiky Shield. The subtractive and additive glow sprites use
             * quarter gradients whose outer texels still carry colour. */
            flags = DXO_RADIAL;
        }
        if (dx_prefix(name, "ew597_hit") && dx_prefix(r, "hikari_center")) flags = DXO_RADIAL;
        if (dx_prefix(name, "ew597_mist") && dx_prefix(r, "mist_")) flags = DXO_EDGE;
    } else if (name[2] == '6' && dx_prefix(name, "ew612_charge") && !name[12] &&
               (dx_prefix(r, "light") || dx_prefix(r, "ring"))) {
        /* Power-Up Punch. The charge light and contracting rings share
         * a low centre. Keep their full circles as the camera holds. */
        flags = DXO_CONTACT;
        opacity = dx_prefix(r, "light") ? 0.66f : 0.85f;
    } else if (name[2] == '6' && dx_prefix(name, "ew662_at_hit01") && !name[14]) {
        /* Spirit Shackle. The floor slices the core and cloud at two
         * different heights. Keep the tapered atlas corners on the base
         * and leave the arrows and ground shadow at their scene depth. */
        if (dx_prefix(r, "fire_base02_nor") && !r[15]) {
            flags = DXO_EDGE | DXO_CONTACT;
            opacity = 0.78f;
        } else if (dx_prefix(r, "fire_object02_")) {
            flags = DXO_CONTACT;
            opacity = 0.78f;
        } else if (dx_prefix(r, "ball_add") || dx_prefix(r, "grow")) {
            flags = DXO_CONTACT;
            opacity = 0.65f;
        }
    } else if (name[2] == '6' && dx_prefix(name, "ew668_df_smoke") && !name[14] &&
               dx_prefix(r, "flash")) {
        flags = DXO_CONTACT;
        opacity = 0.57f;
    } else if (name[2] == '6' && (dx_prefix(name, "ew668_at_heal01") ||
                                 dx_prefix(name, "ew668_at_heal02")) && !name[15]) {
        /* Strength Sap. Both healing passes mirror quarter-circle
         * textures on two axes. Keep the complete rings, highlights and
         * sparks together without moving the travelling stream. */
        if (dx_prefix(r, "flash") || dx_prefix(r, "ring01") || dx_prefix(r, "particle")) {
            flags = DXO_CONTACT;
            opacity = dx_prefix(r, "flash") ? 0.57f : 0.78f;
        }
    } else if (name[2] == '6' && dx_prefix(name, "ew682_at_body_fire") && !name[18] &&
               dx_prefix(r, "fire_body2") && !r[10]) {
        /* Burn Up subtracts an inverted noise map from two flame masks.
         * Clamp negative alpha before the clear margins wrap to red. */
        flags = DXO_HALO;
    } else if (name[2] == '6' && dx_prefix(name, "ew679_at_spin")) {
        /* Lunge. The large camera-facing launch flash spans the floor.
         * Leave the actor and spinning lines visible inside the light. */
        if (dx_prefix(r, "flash") || dx_prefix(r, "sin")) {
            flags = DXO_CONTACT;
            opacity = dx_prefix(r, "flash2") ? 0.28f : 0.58f;
        }
    } else if (name[2] == '6' && dx_prefix(name, "ew669_")) {
        /* Solar Blade's two overlapping sets each draw a core, tint
         * and rim. Preserve the colour of each layer in one pass. */
        if (dx_prefix(name, "ew669_beam")) {
            flags = DXO_BEAM;
            opacity = 0.32f;
            if (dx_prefix(r, "main_base")) opacity = 0.52f;
            else if (dx_prefix(r, "main_rim")) opacity = 0.24f;
            else if (dx_prefix(r, "flash")) opacity = 0.19f;
            else if (dx_prefix(r, "right") || dx_prefix(r, "left")) opacity = 0.075f;
            else if (dx_prefix(r, "wind") || dx_prefix(r, "shock_")) opacity = 0.17f;
        } else if (dx_prefix(name, "ew669_charge") && !name[12] &&
                   (dx_prefix(r, "glow") || dx_prefix(r, "light") || dx_prefix(r, "ring2_line"))) {
            /* Four radial quads share the caster's ground point. Clear
             * the floor, keeping the sphere and motes in world depth. */
            flags = DXO_CONTACT;
            opacity = 0.57f;
        } else if (dx_prefix(name, "ew669_at_ground")) {
            opacity = dx_prefix(r, "ground1") ? 0.55f : 0.35f;
        } else if (dx_prefix(name, "ew669_sun_impact")) opacity = 0.43f;
        else if (dx_prefix(r, "smok")) opacity = 0.29f;
    } else if (name[2] == '7') {
        if (dx_prefix(name, "ew704_muzzle") && !name[12] && dx_prefix(r, "base_")) {
            /* Shell Trap. The expanding star crosses the floor. Bias all
             * four layers together, leaving smoke and sparks in world depth. */
            flags = DXO_CONTACT;
            if (dx_prefix(r, "base_add") && !r[8]) flags |= DXO_HALO;
        } else if (dx_prefix(name, "ew706_df_tooth") && !name[14] && dx_prefix(r, "hit_tooth_")) {
            /* Clamp the animated subtraction at the fang silhouette. */
            flags = DXO_HALO;
        } else if (dx_prefix(name, "ew708_ghost_fire") && !name[16] &&
                   dx_prefix(r, "glow") && !r[4]) {
            /* Shadow Bone scrolls the glow into its quad boundary.
             * Taper only that sprite, keeping the flames and bone intact. */
            flags = DXO_RADIAL;
        } else if (dx_prefix(name, "ew744_charge") &&
            (dx_prefix(r, "glow_first") || dx_prefix(r, "center_loop") ||
             dx_prefix(r, "imp_glow") || dx_prefix(r, "ring"))) {
            /* Dynamax Cannon. Keep the camera-facing light and rings
             * clear of the floor without pulling the sphere or sparks. */
            flags = DXO_CONTACT;
        } else if (dx_prefix(name, "ew756_Court_end") && !name[15] &&
                   dx_prefix(r, "balls_Copy1") && !r[11]) {
            /* Four overlapping additive spheres per pulse on each
             * side. Keep the colour through the staggered landings. */
            flags = DXO_BEAM | DXO_RIM;
            opacity = 0.19f;
        } else if (((dx_prefix(name, "ew777_light") && !name[11]) ||
                    (dx_prefix(name, "ew777_hit") && !name[9])) &&
                   (dx_prefix(r, "glow") || dx_prefix(r, "BG_ring") ||
                    (dx_prefix(r, "ring") && !r[4]))) {
            /* Decorate projects light from floor level. Clear the
             * lower halves of the glow and ring cards only, leaving
             * the cream, strawberries and mesh at scene depth. */
            flags = DXO_CONTACT;
            opacity = 0.64f;
        } else if (dx_prefix(name, "ew781_hit_main01") && dx_prefix(r, "glow_flor")) {
            /* Behemoth Blade's projected yellow glow meets the floor. */
            flags = DXO_CONTACT;
            opacity = 0.57f;
        } else if (dx_prefix(name, "ew779_") && dx_prefix(r, "smoke2_in")) {
            flags = DXO_EDGE;
            opacity = 0.69f;
        } else if (dx_prefix(name, "ew787_df_hit") && dx_prefix(r, "hit_kem")) {
            flags = DXO_EDGE;
            opacity = 0.70f;
        } else if (dx_prefix(name, "ew795_G_Storm_n")) {
            /* The authored sky extends beyond roofs and hanging banners
             * in enclosed rooms. Fit it inside their view-space depth. */
            flags = DXO_SKY;
        } else if (dx_prefix(name, "ew795_hit") || dx_prefix(name, "ew795_beam")) {
            if (dx_prefix(r, "beam_base")) {
                /* The third slot is a white brightness input. Adding
                 * its alpha to the two moving layers flattens the beam. */
                flags = DXO_COLUMN | DXO_BEAM | DXO_RIM;
                opacity = 0.54f;
            } else if (dx_prefix(r, "beam_core") || dx_prefix(r, "beam_first_add")) {
                flags = DXO_BEAM | DXO_RIM;
                opacity = 0.30f;
            } else if (dx_prefix(r, "beam_aura") || dx_prefix(r, "beam_glow")) {
                flags = DXO_BEAM;
                if (dx_prefix(r, "beam_aura")) flags |= DXO_RIM;
                opacity = 0.49f;
            } else if (dx_prefix(r, "fire_hashira") || dx_prefix(r, "glow_imp")) {
                flags = DXO_EDGE;
            } else if (dx_prefix(r, "fire_bashi") || dx_prefix(r, "hit_shock_imp")) {
                flags = DXO_EDGE | DXO_CONTACT;
                opacity = 0.78f;
            }
        }
    } else if (name[2] == '8') {
        /* Terrain Pulse. Only these two upright additive quads have
         * a free distortion sampler and a ground origin. */
        if (dx_prefix(name, "ew805_aura_no") && !name[13] &&
            ((dx_prefix(r, "noiseScrol") && !r[10]) ||
             (dx_prefix(r, "noiseScrol_OneShot") && !r[18])) &&
            U8(r, R_SHADER_TYPE) == 2 && tex[0] && tex[1] && tex[2]) {
            flags = DXO_AURA;
        }
        if (dx_prefix(name, "ew810_injection") && !name[15] &&
            (dx_prefix(r, "smoke") || dx_prefix(r, "kem_")) && U8(r, R_BILLBOARD)==0) {
            /* Fade upright Corrosive Gas puffs at the floor while
             * preserving the two horizontal decals and the hit. */
            flags = DXO_EDGE | DXO_GROUND_FADE;
            opacity = 0.63f;
        }
        /* Wicked Blow's launch camera skims the floor. The usual contact
         * depth still clips the bottom of the central puff at +51. Keep
         * the moving plumes, wind, debris and flashes in scene depth. */
        if (dx_prefix(name, "ew817_at_smoke") && !name[14] && dx_prefix(r, "smoke_center") && !r[12]) {
            flags = DXO_FOREGROUND;
            opacity = 0.68f;
        } else if (((dx_prefix(name, "ew801_muzzle") && !name[12]) ||
                    (dx_prefix(name, "ew801_tok_water") && !name[15])) &&
                   dx_prefix(r, "smoke") && !r[5]) {
            /* Shell Side Arm. Both smoke emitters magnify and offset
             * the same mask. Taper the card edges in fixed coordinates
             * without affecting the projectile, rings or ground trail. */
            flags = DXO_EDGE;
        } else if (dx_prefix(name, "ew823_hit02") && !name[11] && dx_prefix(r, "smoke02") && !r[7]) {
            flags = DXO_CONTACT;
            opacity = 0.68f;
        }
    }
    if (tex[2]) flags &= ~(DXO_EDGE | DXO_RADIAL);
    dxo_flags = flags;
    dxo_opacity = opacity;
}
