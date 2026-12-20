// =====================================================================================
// T6 DARK SURVIVAL  --  COMPLETE GAMETYPE (core + vendors)
// =====================================================================================
// Wave-based co-op survival for STOCK BO2 / Wii U. Dog swarms, riot-shield bosses, a
// mystery cache, vendors on the Domination flags, and a storm-dark combat phase.
//
// Authoritative mode source; see HANDOFF_codex_darksurvival.md for edit boundaries.
// Dog tactics use the installed Wii U replacefunc extension documented in
// SPEC_replacefunc_rpl_patch.md. All actor animation/movement commands remain stock MP.
// =====================================================================================
#include maps\mp\_utility;
#include common_scripts\utility;
#include maps\mp\gametypes\_hud_util;
#include maps\mp\gametypes\_hud_message;
#include maps\mp\gametypes\_globallogic;
#include maps\mp\gametypes\_globallogic_audio;   // set_music_on_player -- combat music
#include maps\mp\gametypes\_callbacksetup;
#include maps\mp\gametypes\_gameobjects;
#include maps\mp\gametypes\_spawning;
#include maps\mp\gametypes\_spawnlogic;
#include maps\mp\gametypes\_class;
#include maps\mp\gametypes\_rank;
#include maps\mp\killstreaks\_killstreaks;


// -------------------------------------------------------------------------------------
// GAMETYPE ENTRY
// -------------------------------------------------------------------------------------
main()
{
    // This PC package includes the custom bank. Direct map launches can skip
    // the mode-selection settings CFG; default on, preserving explicit 0.
    if ( getdvar( "surv_custom_audio" ) == "" )
        setdvar( "surv_custom_audio", "1" );
    // Register before spawning or entering any dog animation script. Only marked wave
    // actors get the new behavior; unmarked actors retain the stock function bodies.
    replacefunc( maps\mp\animscripts\dog_move::shouldrun, ::surv_dog_should_run );
    replacefunc( maps\mp\animscripts\dog_combat::meleebiteattackplayer, ::surv_dog_bite );
    replacefunc( maps\mp\animscripts\dog_pain::main, ::surv_dog_pain );
    // ui_gametype must remain the real script token (k9), but the
    // custom-game-name dvar is presentation-only.
    setdvar( "fshCustomGameName", "Project Kennel" );
    setdvar( "ui_gametype_text", "Project Kennel" );
    setdvar( "ui_netGametypeName", "Project Kennel" );
    setdvar( "ui_customModeName", "Project Kennel" );

    maps\mp\gametypes\_globallogic::init();
    maps\mp\gametypes\_callbacksetup::setupcallbacks();
    maps\mp\gametypes\_globallogic::setupcallbacks();

    // PvE co-op: humans on allies, every enemy (dogs and boss bots) on axis.
    level.teambased = 1;

    registertimelimit( 0, 1440 );
    registerscorelimit( 0, 0 );
    registerroundlimit( 0, 1 );
    registernumlives( 0, 0 );

    level.onprecachegametype   = ::surv_onprecache;
    level.onstartgametype      = ::surv_onstart;
    level.onspawnplayer        = ::surv_onspawn;
    level.onspawnplayerunified = ::surv_onspawn_unified;
    level.onplayerkilled       = ::surv_onplayerkilled;
    level.onplayerdamage       = ::surv_onplayerdamage;
    level.onplayerscore        = ::surv_onplayerscore;
    level.givecustomloadout    = ::surv_give_loadout;
    level.callbackactorkilled  = ::surv_onactorkilled;
    level.callbackactordamage  = ::surv_onactordamage;   // Pack-a-Punch double damage
    level.mayspawn             = ::surv_mayspawn;        // downed players stay down

    // This is the enemy K9 inbound group registered by the stock dogs killstreak. It replaces
    // the misleading "Free for All" callout with a thematic warning using shipped VO only.
    game["dialog"]["gametype"] = "dogs_mp_enemy_start";

    // EXACTLY 5 columns. All 21 genuine scripts pass 5; passing 4 is an invisible
    // "1 script error" that cost ~15 boots before the static checker existed.
    setscoreboardcolumns( "score", "kills", "deaths", "", "" );
}

// -------------------------------------------------------------------------------------
// PRECACHE + CONFIG
// -------------------------------------------------------------------------------------
surv_onprecache()
{
    precachemodel( "t6_wpn_supply_drop_ally" );    // vendor plinth
    precachemodel( "prop_suitcase_bomb" );          // the "laptop" -- see surv_vendor.gsc
    precachemodel( "t6_wpn_uav_radio_world" );       // the original double-points test radio
    precachemodel( "german_shepherd_vest" );
    precachemodel( "german_shepherd_vest_black" );
    precachemodel( "zombie_wolf" );                // imported KENNEL dog visual

    precacheshader( "black" );
    precacheshader( "white" );
    // Custom MP HUD materials supplied by the mode fastfile. Each marker name is shared by
    // its floating world icon and compass objective where both channels are present.
    precacheshader( "armory_hud_ub" );
    precacheshader( "perk_hud_ub" );
    precacheshader( "supplies_hud_ub" );
    precacheshader( "hardpoint_here_hud_ub" );
    precacheshader( "double_points_hud_ub" );
    precacheshader( "revive_me_hud_ub" );
    precacheshader( "pack_hud_ub" );
    precacheshader( "tier1_hud_ub" );
    precacheshader( "tier2_hud_ub" );
    precacheshader( "tier3_hud_ub" );
    precacheshader( "jugg_ub" );
    precacheshader( "jugg_pro_ub" );
    precacheshader( "speed_cola_ub" );
    precacheshader( "speed_cola_pro_ub" );
    precacheshader( "stammin_up_ub" );
    precacheshader( "stammin_up_pro_ub" );
    precacheshader( "quick_revive_ub" );
    precacheshader( "quick_revive_pro_ub" );
    precacheshader( "double_tap_ub" );
    precacheshader( "double_tap_pro_ub" );
    precachemodel( "tag_origin" );
    precachemodel( "german_shepherd_vest_black" );    // ELITE dogs
    precachemodel( "p6_dogtags_friend" );             // REVIVE marker (kill confirmed tags)
    // Zombies assets explicitly imported into unbound_mp, with their MP dependencies.
    precachemodel( "zombie_ammocan" );
    precachemodel( "zombie_x2_icon" );
    precachemodel( "p6_anim_zm_buildable_pap" );
    precachemodel( "zm_collision_perks1" ); // separate native PaP hull from the MP hull test
    precachemodel( "c_zom_player_cdc_fb" );
    precachemodel( "c_zom_hazmat_viewhands_light" );
    precacheitem( "raygun_mark2_mp" );
    precacheitem( "raygun_mark2_upgraded_mp" );
    precachemodel( "veh_t6_drone_supply" );            // animated exfil helicopter
    precachevehicle( "heli_supplydrop_mp" );

    // ⭐ EVERY WEAPON THE SCRIPT CAN HAND OUT MUST BE PRECACHED HERE.
    // The script had ZERO precacheitem calls while calling giveweapon()/givemaxammo() on
    // fixed refs -- and giveweapon() on a non-precached item is a script error on this
    // build, which was the supplies-crate fault: the grenade rows were not precached. With
    // class selection disabled there is no loadout path precaching them for us either.
    // Survival supplies only C4 and Semtex. C4 also keys the per-player Pro-perk secret.
    // ⚠ precacheitem is only legal from onprecachegametype, before the first wait.
    precacheitem( "satchel_charge_mp" );        // C4
    precacheitem( "sticky_grenade_mp" );        // SEMTEX

    // loadout + boss weapons, same rule
    precacheitem( "knife_mp" );
    precacheitem( "fnp45_mp" );
    precacheitem( "fiveseven_mp" );
    precacheitem( "judge_mp" );
    precacheitem( "kard_mp" );
    precacheitem( "riotshield_mp" );

    // The Radio keeps only the Sentry Gun. The revive terminal uses the exact stock S&D
    // defuse weapon so _gameobjects supplies both the animation and progress experience.
    precacheitem( "autoturret_mp" );
    precacheitem( "briefcase_bomb_defuse_mp" );
    // Shared BOOZE bottle from the tested MP Generic Perk Bottle V4 import.
    precacheitem( "zombie_perk_bottle_revive_mp" );
    precachestring( &"MP_DEFUSING_EXPLOSIVE" );

    // Every retail MP firearm from Synergy's proven weapon catalogue. Deliberately excluded:
    // defaultweapon_mp, both knives and the riot shield. Peacekeeper is explicitly included.
    cache_weapons = strtok( "tar21_mp type95_mp sig556_mp sa58_mp hk416_mp scar_mp saritch_mp xm8_mp an94_mp mp7_mp pdw57_mp vector_mp insas_mp qcw05_mp evoskorpion_mp peacekeeper_mp mk48_mp qbb95_mp lsat_mp hamr_mp svu_mp dsr50_mp ballista_mp as50_mp 870mcs_mp saiga12_mp ksg_mp srm1216_mp fiveseven_mp fnp45_mp beretta93r_mp judge_mp kard_mp fiveseven_dw_mp fnp45_dw_mp beretta93r_dw_mp judge_dw_mp kard_dw_mp smaw_mp fhj18_mp usrpg_mp crossbow_mp", " " );

    foreach ( cache_weapon in cache_weapons )
        precacheitem( cache_weapon );

    // Do not reserve a composite attachment weapon during Wii U prematch. The diagnostic
    // loadout is disabled, and this extra asset is a candidate for the countdown crash.
    // Repeating the proven base ref keeps this precache call/import shape loader-safe.
    precacheitem( "fiveseven_mp" );

    surv_build_config();

    // The imported machine replaces the old Demolition-site visual and collision proxies.
    level.surv.pap_model = "p6_anim_zm_buildable_pap";
    level.surv.fx_powerup_on = loadfx( "misc/fx_zombie_powerup_on" );
    level.surv.fx_powerup_grab = loadfx( "misc/fx_zombie_powerup_grab" );
    level.surv.fx_powerup_wave = loadfx( "misc/fx_zombie_powerup_wave" );

    // ---- FX -- ONLY effects a stock script already loadfx()es -----------------------
    // (a loadfx on an FX that is not resident risks the same "could not load default asset"
    // fatal this project has hit before). Owner script in brackets.
    level.surv.fx_fire      = loadfx( "fire/firelp_barrel_pm" );                      // [_global_fx]
    level.surv.fx_fire_big  = loadfx( "vehicle/vfire/fx_vfire_med_12" );              // [_vehicles]
    level.surv.fx_explode   = loadfx( "explosions/fx_grenadeexp_default" );           // [_supplydrop]
    level.surv.fx_emp       = loadfx( "weapon/emp/fx_emp_explosion" );                // [_emp]
    level.surv.fx_elec      = loadfx( "weapon/grenade/fx_prox_grenade_impact_player_spwner" ); // [_proximity_grenade]
    level.surv.fx_dog_eye   = loadfx( "maps/zombie/fx_zombie_dog_eyes" ); // imported stock wolf eyes
    level.surv.fx_dog_fire  = loadfx( "maps/zombie/fx_zombie_dog_fire_trail" ); // imported stock wolf flame
    // ⛔ LOOPS vs ONE-SHOTS. Anything replayed with playfx MUST be a one-shot, or every call
    // leaves a permanent effect behind. The _oneshot variants live in common_mp.
    level.surv.fx_spark     = loadfx( "weapon/grenade/fx_spark_disabled_weapon_oneshot_lg" ); // [common_mp]
    level.surv.fx_zap       = loadfx( "env/electrical/fx_elec_sparking_oneshot" );    // [common_mp]
    level.surv.fx_warn      = loadfx( "weapon/grenade/fx_prox_grenade_wrn_red" );     // [_proximity_grenade]
    level.surv.fx_hp_marker = loadfx( "maps/mp_maps/fx_mp_koth_marker_neutral_1" );  // [koth]
    level.surv.fx_hp_wndw   = loadfx( "maps/mp_maps/fx_mp_koth_marker_neutral_wndw" ); // [koth]
    // koth.csc keys the edge markers by these exact script_fxid names
    level.surv.fx_by_id = [];
    level.surv.fx_by_id["zoneEdgeMarker"]     = level.surv.fx_hp_marker;
    level.surv.fx_by_id["zoneEdgeMarkerWndw"] = level.surv.fx_hp_wndw;

    // the ring Domination draws under a flag (dom.gsc: "misc/fx_ui_flagbase_" + game[team])
    level.surv.fx_ring = undefined;

    if ( isdefined( game["allies"] ) )
        level.surv.fx_ring = loadfx( "misc/fx_ui_flagbase_" + game["allies"] );

    level.surv.fx_exfil_ring = undefined;

    if ( isdefined( game["axis"] ) )
        level.surv.fx_exfil_ring = loadfx( "misc/fx_ui_flagbase_" + game["axis"] );
    level.surv.fx_smoke     = loadfx( "env/smoke/fx_smoke_supply_drop_blue_mp" );     // [_supplydrop]
    // the smoke grenade's lingering cloud -- resident in common_mp (the smoke grenade weapon
    // references it), so it exists on every map. Used as rolling ground mist.
    level.surv.fx_mist      = loadfx( "env/smoke/fx_grenade_smk_ling_w" );            // [common_mp]
}

surv_build_config()
{
    s = spawnstruct();
    // ⚠ PUBLISH FIRST. surv_add_perk() below appends through level.surv.perks, so
    // level.surv must already point at this struct or every one of those calls
    // dereferences an undefined field -- a VM fault inside Scr_LoadGameType, which is
    // exactly where the game froze. Structs are references, so the assignments that
    // follow are still visible through level.surv.
    level.surv = s;

    // ---- economy (design: dog $50, boss reward + perk drop, scaled wave bonus) -------
    s.start_money        = 2500;   // enough for a real opening loadout in the buy phase
    s.reward_dog         = 50;
    s.reward_melee       = 25;
    s.reward_wave_mult   = 100;    // wave completion = wave * 100

    // ---- dog powerups (adapted from stock Zombies cadence to Survival's smaller waves) ---
    s.powerup_score_per_dog = 100;
    s.powerup_score_start    = 667;
    s.powerup_drop_increment = 2667;
    s.powerup_drop_max       = 4;
    s.powerup_random_chance  = 20; // basis points: 2 percent per eligible dog

    // ---- waves ----------------------------------------------------------------------
    s.intermission_time  = 60;     // buy phase between waves, seconds
    s.opening_buy_time   = 60;     // buy phase BEFORE wave 1, on map start
    s.first_wave_delay   = 10;
    s.wave_spawn_delay   = 5;      // grace AFTER the wave banner before anything spawns, so
                                   // the storm has rolled in before the dogs arrive
    s.active_cap_desired = 12;     // concurrent live enemies
    s.transition_time    = 5;      // ⚠ atmosphere ramp seconds -- deliberately gentle

    // ---- players --------------------------------------------------------------------
    s.max_players        = 4;      // design cap
    s.player_health      = 750;   // doubled 09-11 (was 375)   // +50% (was 250). level.playermaxhealth + per-spawn re-assert
    s.health_regen_time  = 12;

    // ---- enemy scaling --------------------------------------------------------------
    s.dog_base_health    = 90;
    s.dog_health_per     = 0.10;   // health = base * (1 + wave*0.10)

    // ---- ATMOSPHERE -----------------------------------------------------------------
    // Dark, stormy, overcast. NOT night vision -- `default_night` is the NVG visionset and
    // reads green, which is the wrong register for horror. Instead we drive the same
    // levers every map's own createart script uses (verified retail in mp_hijacked_art.gsc
    // and mp_turbine_art.gsc), so nothing here is a novel code path:
    //     r_lightGridEnableTweaks / r_lightGridIntensity / r_lightGridContrast
    //     visionstore_glowTweak*   (bloom + desaturation)
    //     setvolfog(18 args)       -- volumetric fog with a native transition time
    //
    // ⚠ light_dark is a FLOOR, never 0: at 0 the world is unreadably black and players
    // cannot fight. 0.30 is dim-but-playable; the clamp below enforces the floor even if
    // this value is edited down later.
    s.light_dark         = 0.30;

    // storm fog: cold slate grey-blue, pulled in close. No green anywhere.
    s.fog_start          = 160;
    s.fog_half           = 750;
    s.fog_halfheight     = 900;
    s.fog_r              = 0.10;
    s.fog_g              = 0.11;
    s.fog_b              = 0.14;
    s.fog_sun_r          = 0.20;
    s.fog_sun_g          = 0.21;
    s.fog_sun_b          = 0.26;
    s.fog_opacity        = 0.95;
    // clear-air preset for intermission. The map's own baked fog values cannot be read
    // back at runtime (getfogsettings() is dev-only), so "normal" is honest clear air
    // rather than a byte-exact restore of the map default.
    // ---- STORM VISIONSET ------------------------------------------------------------
    // vision_pick = "" means "cycle vision_try, one per wave, and print the name" so a
    // single match evaluates every candidate. Set it to the winner to lock it in.
    // ⛔ THE DEV VISION CYCLER IS GONE. It bound JUMP to "step to the next visionset", which
    // collided with JUMP-to-exit in the shop menu, and -- because surv_atmosphere_ramp()
    // bailed out whenever it was on -- it silently disabled the storm for the whole match.
    // ⛔⛔ THE VISIONSET SWITCH IS OFF BY DEFAULT (user, 09-11: black screen on PC).
    // vision_pick = "" used to mean "cycle vision_try, one per wave" -- a leftover from
    // choosing a storm look. That list contains "death", "mp_nuked", "mpoutro" and friends:
    // a visionset that does not exist for the loaded map, or the death one, renders the
    // WORLD BLACK. Wii U shrugged at most of them; PC does not. The look comes from the haze
    // layer and the fog, neither of which can black anything out.
    // To experiment again: set vision_use = 1 and vision_pick to ONE name, never the cycler.
    // ⛔ OFF by default with the visionset switch: the two renderer levers that blacked PC
    // out. The look is the haze layer plus the fog, neither of which can black anything out.
    // ⭐ the DIMMER is back on: light grid only, never the film pipeline (see surv_grade).
    s.enable_grade  = 1;
    // Original normal-wave light-grid look. Blackout remains removed as a round type.
    s.grade_ambient = 0.28;
    s.grade_contrast = 1.25;

    // ---- armor (design: L1 25% / L2 40% / L3 50%, degrades, repairable) --------------
    s.armor_reduction    = [];
    s.armor_reduction[0] = 0.0;
    s.armor_reduction[1] = 0.25;
    s.armor_reduction[2] = 0.40;
    s.armor_reduction[3] = 0.50;
    // ---- perk pool -------------------------------------------------------------------
    // RADIO purchases and boss tokens share this per-player pool. Empty specialty lists are
    // scripted perks; the others use corpus-confirmed MP specialty names.
    s.perks      = [];
    // Keep the complete coloured labels constant and bounded: the HUD can show at most
    // the 32 ownership combinations of these five catalogue-order strings.
    surv_add_perk( "JUGGERNOG",    "",                                                                                          "^1JUGGERNOG^7" );
    surv_add_perk( "SPEED COLA",   "specialty_fastweaponswitch specialty_fastequipmentuse",                                    "^2SPEED COLA^7" );
    surv_add_perk( "STAMIN-UP",    "specialty_movefaster specialty_sprintrecovery specialty_longersprint specialty_unlimitedsprint", "^7STAMIN-UP^7" );
    surv_add_perk( "QUICK REVIVE", "",                                                                                          "^5QUICK REVIVE^7" );
    surv_add_perk( "DOUBLE TAP",   "specialty_rof",                                                                             "^3DOUBLE TAP^7" );

    s.juggernog_health_bonus = 250;
    s.juggernog_pro_bonus    = 100;
    s.staminup_pro_speed     = 1.20;
    s.pro_perk_c4_radius     = 180;


    // ---- audio ----------------------------------------------------------------------
    // Every alias below appears as a literal argument to play*() somewhere in the genuine
    // MP corpus, which is the only real proof an alias exists on this build.
    s.snd_wave_start  = "evt_pa_warn";
    s.snd_thunder     = "mpl_lightning_flyover_boom";
    s.snd_thunder_far = "mpl_lightning_bomb_incoming";
    s.snd_wind        = "evt_window_wind";
    s.snd_crunch      = "chr_crunch";
    s.snd_heartbeat   = "mpl_player_heartbeat";
    s.snd_buy         = "uin_alert_cash_register";
    s.snd_deny        = "mpl_hit_alert_low";
    s.snd_unavailable = "mpl_hit_alert_low";
    s.snd_supply_buy  = "mpl_killconfirm_tags_pickup";
    s.snd_gamble      = "uin_gamble_perk";
    s.snd_power_drop  = "mpl_killconfirm_tags_drop";
    s.snd_power_pickup = "mpl_oic_bullet_pickup";
    s.snd_max_ammo_voice = "ub_max_ammo";
    s.snd_double_points_voice = "ub_double_points";
    s.snd_promotion   = "uin_rank_promotion";
    s.snd_attachment  = "fly_fire_select_button";
    s.snd_attachment_explosive = "wpn_gl_rifle_bass_swt";
    s.snd_wager_win   = "mpl_wager_top3_gain";
    s.snd_wager_loss  = "mpl_wager_top3_loss";
    s.snd_moveup      = "mpl_ss_moveup_sting";
    s.snd_secret      = "mpl_ss_firstplace_sting";
    s.snd_radio       = "mpl_kls_radio_chatter_walla";
    s.snd_hardpoint   = "mpl_minimap_scan";
    s.snd_hardpoint_win = "mpl_hq_cap_us";
    s.snd_armor_break = "wpn_riotshield_destroy";
    // ⭐ corpus-verified music aliases. mus_suspense_01..06 are the eerie
    // sustained beds; mus_match_end closes the game out; mpl_ui_timer_countdown
    // is the stock end-of-match countdown tick.
    s.snd_countdown   = "mpl_ui_timer_countdown";
    s.mus_wave        = [];   // ⚠ MUST precede the indexed writes, exactly like vision_try
    s.mus_wave[0]     = "mus_suspense_01";
    s.mus_wave[1]     = "mus_suspense_02";
    s.mus_wave[2]     = "mus_suspense_03";
    s.mus_wave[3]     = "mus_suspense_04";
    s.mus_wave[4]     = "mus_suspense_05";
    s.mus_wave[5]     = "mus_suspense_06";
    s.snd_perk        = "uin_gamble_perk";

    // Extraction begins after completed waves only; never during the opening buy phase.
    s.exfil_every       = 5;
    s.exfil_radius      = 120;
    s.exfil_fly_height  = 600;
    s.exfil_climb_min   = 200;
    s.exfil_climb_max   = 600;
    s.exfil_fly_dist    = 8000;
    s.exfil_escape_time = 20;

    // ---- master switches ------------------------------------------------------------
    // Each subsystem can be turned off without a recompile of the others. If a boot goes
    // wrong these are the bisect handles -- flip one, rebuild, retest.
    s.enable_atmosphere = 1;
    // ---- dogs: speed (setentityanimrate -- dogs move by animation, so the anim rate IS the
    // speed), elites, and the stock-regen guard. 1.0 = stock.
    s.dog_rate_base     = 0.25;    // existing normal-round pursuit pacing
    s.dog_rate_storm    = 0.65;    // charged dogs are still the quick ones
    s.dog_rate_volatile = 0.45;    // heavy, about to explode
    s.dog_rate_elite    = 0.62;
    s.dog_rate_last     = 0.78;    // the final dog of a wave hunts you down
    s.dog_flanker_pct   = 25;
    s.dog_stalker_pct   = 10;
    s.dog_stalk_ms      = 5000;    // starts near a player, never at the distant spawn
    s.dog_flank_ms      = 6000;
    s.dog_approach_dist = 1100;
    s.dog_telegraph_pct = 30;
    s.dog_telegraph_sec = 0.35;
    s.dog_recovery_sec  = 0.35;
    s.dog_attack_cd_ms  = 3000;
    s.dog_pain_pct      = 25;
    s.dog_pain_cd_ms    = 3500;
    s.elite_chance_base = 6;       // percent, + 1 per wave, capped
    s.elite_chance_cap  = 25;
    s.elite_hp_mult     = 2.2;
    s.reward_elite      = 250;
    // skill money
    s.reward_flawless   = 500;     // a wave without taking a hit
    s.combo_window      = 2500;    // ms between kills to keep a combo
    s.combo_step        = 25;      // bonus per combo level
    s.combo_cap         = 10;
    // solo mercy revive: one free pick-up per match, from this wave on
    s.mercy_wave        = 10;
    // ---- unreachable-spot check: a player the dogs cannot PATH to is on a glitch spot
    s.glitch_check      = 1;
    s.glitch_period     = 0.5;     // continuously sample whether any living dog can path here
    s.glitch_timeout_ms = 3000;    // three seconds without a reachable verdict
    s.hp_occupied       = 0;
    s.hp_showing        = 0;       // the hardpoint owns the countdown pair while it runs
    s.vendor_objective  = 1;       // compass / minimap marker for the stations
    s.enable_mist       = 0;       // clarity pass: no ground-smoke haze
    s.mist_every        = 3.0;     // seconds between puffs, per player
    s.mist_min          = 350;     // puff distance band from the player
    s.mist_max          = 900;
    s.enable_vendors    = 1;
    s.enable_waypoints  = 1;
    s.enable_ambience   = 1;

    // ---- feature pass 2 -----------------------------------------------------------------
    // ⭐ special ("boss") rounds are RANDOM: the next one lands 4-6 waves after the last,
    // and its type is drawn at random rather than rotating in order.
    s.special_min_gap   = 4;
    s.special_max_gap   = 6;
    s.special_next      = 0;       // decided at runtime
    s.special_types     = [];      // ⚠ MUST precede the indexed writes
    s.special_types[0]  = "volatile";
    s.special_types[1]  = "storm";
    s.special           = "";

    s.pap_every         = 3;    // FROM this wave on, every buy phase       // Pack-a-Punch falls in the buy phase after every 3rd wave
    s.pap_price         = 5000;
    s.pap_tier_max      = 4;
    // 4 upgrade tiers, one camo each (indices are tunable -- Synergy's slider covers 1-45)
    s.pap_camos         = [];
    // ⚠ 34 and 44 rendered as NO camo -- the usable range ends below them. 15 and 23 both
    // worked, so all four tiers now sit inside the proven band.
    s.pap_camos[0]      = 8;
    s.pap_camos[1]      = 15;
    s.pap_camos[2]      = 20;
    s.pap_camos[3]      = 23;
    s.pap_tier_dmg      = [];
    s.pap_tier_dmg[0]   = 2.0;
    s.pap_tier_dmg[1]   = 2.6;
    s.pap_tier_dmg[2]   = 3.2;
    s.pap_tier_dmg[3]   = 4.0;
    // Weapon-specific Pack-a-Punch personality. These deliberate-fire weapons gain explosive
    // impacts only while fitted with Laser Sight (steadyaim), creating an attachment tradeoff.
    // 334 ms is a true maximum of three scripted explosions in any one-second window.
    s.pap_explosive_weapons = "870mcs_mp ballista_mp dsr50_mp fiveseven_mp fnp45_mp judge_mp ksg_mp sa58_mp svu_mp as50_mp";
    s.pap_explosive_interval = 334;
    s.pap_lure_serial = 0;
    s.pap_lure_active = 0;
    s.pap_last          = -1;
    s.pap_vendor_clearance = 256; // keep its prompt/use area clear of every vendor

    s.hp_first_wave     = 2;       // hardpoints from wave 2 on
    s.hp_delay          = 20;      // seconds into the wave (after the spawn delay)
    s.hp_hold_time      = 20;      // seconds a human must stand in the zone (cumulative)
    s.hp_reward_base    = 500;
    s.hp_reward_step    = 100;     // + per wave
    s.hp_last           = -1;

    s.revive_hold       = 5;       // seconds held, same as the SD bomb defuse
    s.revive_objects    = [];

    s.end_result_time   = 5.0;

    // tint (full-screen HUD layers): dark + grey haze = overcast, NOT red
    // ⛔ tint_dark is DEAD (the black layer blacked PC out). Haze only, both platforms.
    s.sun_scale         = 0.22;    // original normal-wave sun scale
    s.sun_scale_volatile = 0.10; // match the normal wave's shared storm-dark lighting
    s.sun_scale_storm    = 0.10;
    s.grade_ambient_volatile = 0.16;
    s.grade_ambient_storm    = 0.16;
    s.grade_contrast_special = 1.30;
    s.grenade_stack_max = 1;
    // Muted warm/red sky, not the old saturated 2000 K orange wash. Mirrored in CSC.
    s.sky_temp_volatile = 4000;
    s.sky_temp_neutral  = 6500;
    s.sky_temp_storm    = 4500;
    s.sky_intensity_normal = 0.42;
    s.sky_intensity_volatile = 0.12;
    s.sky_intensity_storm = 0.12;
    s.sky_rotate_step   = 0.20;    // 2 degrees/second at 10 Hz: smooth without command spam

    // ---- VOLUMETRIC FOG ---------------------------------------------------------------
    // ⛔ THIS, NOT THE TINT, IS WHAT BLACKED THE SCREEN OUT ON PC. The old values were
    // near plane 110 / half plane 650 at 0.92 opacity in a 0.30 grey: fog starting a metre
    // in front of the player and reaching full density inside 650 units is a wall, and a
    // dark one. Wii U showed little of it, PC honours it fully -- so it read as "the tint
    // is broken" on one platform and was invisible on the other.
    // The rule now: the near plane is far enough to leave the fight clear, the half plane is
    // far enough to fade the map rather than hide it, and the colour matches the haze so the
    // two read as one overcast rather than two greys fighting.
    // Thick again now that the BLACK SCREEN is known to have been the visionset switch, not
    // this. Still not the original 110 / 650 at 0.92: that put full-density fog a metre from
    // the player's face. These read as heavy weather with the fight in front of you legible.
    s.fog_start         = 320;
    s.fog_half          = 1500;
    s.fog_halfheight    = 900;
    s.fog_r             = 0.36;    // grey, close to the haze so the two read as one sky
    s.fog_g             = 0.38;
    s.fog_b             = 0.42;
    s.fog_sun_r         = 0.44;
    s.fog_sun_g         = 0.46;
    s.fog_sun_b         = 0.50;
    s.fog_opacity       = 0.85;
}

surv_add_perk( label, specialties, hud_label )
{
    p = spawnstruct();
    p.label = label;
    p.hud_label = hud_label;
    p.list = [];

    if ( specialties != "" )
        p.list = strtok( specialties, " " );

    level.surv.perks[ level.surv.perks.size ] = p;
}

// _gameobjects::main() keeps an entity when script_gameobjectname is "[all_modes]". Survival
// uses the universal FFA spawn set plus only the objective roots/visuals named below; promote
// those exact entities before running a Dom-only filter instead of admitting every entity from
// three other game modes. No map, model or coordinate is special-cased here.
surv_preserve_crossmode_map_entities()
{
    // Search & Destroy's pickup model/trigger is authored on every retail MP map. Record its
    // location before the Dom-only gameobject filter removes it. Never use the plant sites.
    level.surv.exfil_spots = [];

    foreach ( bomb in getentarray( "sd_bomb", "targetname" ) )
        level.surv.exfil_spots[level.surv.exfil_spots.size] = bomb.origin;

    if ( level.surv.exfil_spots.size == 0 )
    {
        foreach ( pickup in getentarray( "sd_bomb_pickup_trig", "targetname" ) )
            level.surv.exfil_spots[level.surv.exfil_spots.size] = pickup.origin;
    }

    foreach ( spawnpoint in getentarray( "mp_dm_spawn", "classname" ) )
        spawnpoint.script_gameobjectname = "[all_modes]";

    foreach ( root in getentarray( "hq_hardpoint", "targetname" ) )
    {
        foreach ( ent in surv_visuals_of( root ) )
            ent.script_gameobjectname = "[all_modes]";
    }

    foreach ( root in getentarray( "koth_zone_center", "targetname" ) )
    {
        foreach ( ent in surv_visuals_of( root ) )
            ent.script_gameobjectname = "[all_modes]";
    }

    foreach ( trigger in getentarray( "koth_zone_trigger", "targetname" ) )
        trigger.script_gameobjectname = "[all_modes]";
}

// -------------------------------------------------------------------------------------
// GAMETYPE START
// -------------------------------------------------------------------------------------
surv_onstart()
{
    // Reassert after globallogic initialization so the TDM host cannot replace Survival's column
    // layout. Score is current cash; Kills is credited once per dog actor death.
    setscoreboardcolumns( "score", "kills", "deaths", "", "" );

    // The front-end has several generations of custom-mode title dvars. Publish the same fixed
    // name through all registered forms while leaving g_gametype/ui_gametype on the real loader
    // token. Changing that token would unload the replacement script on PC.
    setdvar( "fshCustomGameName", "Project Kennel" );
    setdvar( "ui_gametype_text", "Project Kennel" );
    setdvar( "ui_netGametypeName", "Project Kennel" );
    setdvar( "ui_customModeName", "Project Kennel" );
    makedvarserverinfo( "ui_gametype_text", "Project Kennel" );
    makedvarserverinfo( "ui_netGametypeName", "Project Kennel" );
    makedvarserverinfo( "ui_customModeName", "Project Kennel" );

    level.disableclassselection = 1;
    level.disablecac            = 1;

    level.timelimit  = 0;
    level.scorelimit = 0;
    level.onforfeit  = ::surv_noforfeit;
    // This callback belongs to this level's K9 gametype only. Never replace _hud_message.gsc.
    level.onteamoutcomenotify = ::surv_result_card;
    // Stock displaygameend keeps the outcome card visible for postroundtime (normally 7 s).
    // Add four seconds here, not to the earlier delay before the results are drawn.
    level.postroundtime = level.postroundtime + 4.0;

    level.playermaxhealth       = level.surv.player_health;
    level.playerhealthregentime = level.surv.health_regen_time;

    setdvar( "bot_MeleeDist", "0" );   // bosses shoot and shield-bash; no knife lunges
    setdvar( "sv_maxclients", "18" );  // headroom: 4 humans + boss bots

    // ---- KILLSTREAKS ARE PURCHASE-ONLY ---------------------------------------------
    // Streaks must come from the Radio Station, never from a kill streak. The obvious
    // lever, level.killstreaksenabled = 0, is WRONG here: _killstreaks.gsc gates
    // givekillstreakinternal() on iskillstreaksenabled() too, so it would also block the
    // ones players pay for. The correct cut is one level up -- stop players from having
    // any streak SELECTIONS. givekillstreakforstreak() then iterates an empty list and
    // awards nothing, while givekillstreak() from the vendor still works.
    // (mp/gamesettings_bwars.cfg sets loadoutKillstreaksEnabled 0 as well; this is the
    //  belt-and-braces half, since the cfg is read before onstartgametype runs.)
    level.loadoutkillstreaksenabled = 0;

    // ---- CFG SAFETY NET ---------------------------------------------------------------
    // ⛔ Everything in mp/gamesettings_*.cfg is re-asserted here, because the cfg is not
    // guaranteed to be the one that loads: on PC this mode runs by OVERRIDING an existing
    // gametype (dm), so the game reads gamesettings_dm.cfg, not ours. _globallogic reads
    // these settings into level fields during its init, which runs BEFORE onstartgametype,
    // so setting the fields here is what actually takes effect.
    level.disableclassselection = 1;      // no create-a-class: survival issues the loadout
    level.perksenabled          = 1;      // purchases/tokens need setperk(); class selection stays off
    level.disableweapondrop     = 1;
    level.playerrespawndelay    = 0;
    level.waverespawndelay      = 0;
    level.numlives              = 0;      // downed players are handled by surv_mayspawn
    level.playerqueuedrespawn   = 0;

    if ( isdefined( level.voip ) )
        level.voip.everyonehearseveryone = 1;

    // ⛔ TEAM CHANGE is NOT a gametype setting: _serversettings.gsc sets
    // level.allow_teamchange = "1" for every private / offline match, and _menus.gsc gates
    // the team menu on that STRING. Survival is co-op -- everyone is on allies, and the
    // hostiles are axis -- so switching sides has to be off.
    // ⛔ clear the renderer dvars FIRST: a previous match (or an older build of this mode)
    // can have left the film pipeline on, and it would black the screen out before any of
    // our own code ran.
    // Renderer dvars persist on a listen-server client. Capture this map's values before
    // resetting anything so every wave and the next match get an exact restore.
    level.surv.sky_rotation_orig = getdvar( "r_skyRotation" );
    level.surv.sky_temp_orig = getdvar( "r_skyColorTemp" );
    level.surv.sky_factor0_orig = getdvar( "r_sky_intensity_factor0" );
    level.surv.sky_factor1_orig = getdvar( "r_sky_intensity_factor1" );
    level.surv.sun_color_orig = getdvar( "r_lightTweakSunColor" );
    level.surv.color_control_orig = getdvar( "cg_useColorControl" );
    level.surv.color_scale_orig = getdvar( "cg_colorScale" );
    level.surv.color_saturation_orig = getdvar( "cg_colorSaturation" );
    level.surv.color_temp_orig = getdvar( "cg_colorTemp" );
    level.surv.sun_orig = getdvarfloat( #"r_lightTweakSunLight" );
    level.surv.sky_temp_orig_f = getdvarfloat( #"r_skyColorTemp" );
    level.surv.sky_factor0_orig_f = getdvarfloat( #"r_sky_intensity_factor0" );
    level.surv.sky_factor1_orig_f = getdvarfloat( #"r_sky_intensity_factor1" );
    level.surv.color_saturation_orig_f = getdvarfloat( #"cg_colorSaturation" );
    level.surv.color_temp_orig_f = getdvarfloat( #"cg_colorTemp" );
    level.surv.sky_generation = 0;
    level.surv.visual_generation = 0;
    level.surv.atmosphere_generation = 0;
    level.surv.visual_sun_color = ( 1, 1, 1 );
    level.surv.visual_color_scale = ( 1, 1, 1 );
    surv_grade_reset();
    // Server-info dvars are part of the normal snapshot and do not alter the clientfield table.
    // The gametype CSC polls this compact state and applies renderer dvars locally.
    makedvarserverinfo( "ui_surv_atmosphere", "0" );
    makedvarserverinfo( "ui_surv_buy_left", 0 );
    setdvar( "ui_surv_buy_left", 0 );
    // The cfg creates this before LUI constructs. Promoting it to serverinfo here makes the
    // authoritative remaining count available to every client's custom lower-left HUD.
    makedvarserverinfo( "ui_surv_enemies_left", 0 );
    setdvar( "ui_surv_enemies_left", 0 );
    level.allow_teamchange = "0";
    setdvar( "ui_allow_teamchange", "0" );

    // create-a-class, re-asserted next to it (the UI reads the dvar, the script the field)
    level.disablecac = 1;
    setdvar( "ui_disableclassselection", "1" );

    level.surv.wave         = 0;
    level.surv.wave_quota   = 0;
    level.surv.wave_spawned = 0;
    level.surv.wave_kills   = 0;
    level.surv.completed_waves = 0;
    level.surv.total_dogs_killed = 0;
    level.surv.play_start_time = gettime();
    level.surv.result_seconds = -1;
    // Enable only in a build whose MP sound bank contains the custom music aliases.
    level.surv.custom_audio = getdvarint( "surv_custom_audio" );
    makedvarserverinfo( "ui_surv_custom_audio", level.surv.custom_audio );
    setdvar( "ui_surv_custom_audio", level.surv.custom_audio );
    // Prevent stock sndstartmusicsystem from launching its random underscore controller.
    // The mode's CSC also silences stock music states, including hard-coded spawn/end states.
    if ( level.surv.custom_audio )
        level.nextmusicstate = "SILENT";
    level.surv.phase        = "intermission";
    level.surv.game_over    = 0;
    level.surv.exfil_id         = 0;
    level.surv.exfil_spot_last  = -1;
    level.surv.exfil_departing  = 0;
    level.surv.exfil_terminal   = undefined;
    level.surv.exfil_heli       = undefined;
    level.surv.powerup_score    = 0;
    level.surv.powerup_increment = level.surv.powerup_drop_increment;
    level.surv.powerup_next     = level.surv.powerup_drop_increment;
    level.surv.powerup_drops    = 0;
    level.surv.powerup_last     = "";
    level.surv.double_points_left = 0;
    level.surv.double_points_serial = 0;
    // Squad-wide music secret: one activation per wave, four total, once per match.
    level.surv.radio_activations = 0;
    level.surv.radio_clips_played = 0;
    level.surv.radio_audio_active = 0;
    level.surv.radio_used_spots = [];
    level.surv.wave_radio = undefined;
    level.surv.radio_music = "deftone_ee";

    // The stock lower-left TDM block is the allies team score. Use it as the shared round
    // counter while each player's scoreboard Score column remains their current money.
    [[ level._setteamscore ]]( "allies", 0 );
    [[ level._setteamscore ]]( "axis", 0 );
    // Spawn framework. mp_dm_spawn exists on every stock MP map (all support FFA) so it is
    // the universal spawn set. Preserve only the exact cross-mode entities Survival consumes,
    // then filter the rest of the map exactly as Domination does. This is deliberately
    // map-agnostic: allowing all of "dm", "hq" and "koth" kept unrelated mode-specific props
    // (including cars on some B-flag sites) which stock Domination correctly removes.
    level.spawnmins = ( 0, 0, 0 );
    level.spawnmaxs = ( 0, 0, 0 );
    surv_preserve_crossmode_map_entities();
    allowed = [];
    allowed[0] = "dom";
    maps\mp\gametypes\_gameobjects::main( allowed );

    maps\mp\gametypes\_spawning::create_map_placed_influencers();
    maps\mp\gametypes\_spawnlogic::addspawnpoints( "allies", "mp_dm_spawn" );
    maps\mp\gametypes\_spawnlogic::addspawnpoints( "axis",   "mp_dm_spawn" );
    maps\mp\gametypes\_spawning::updateallspawnpoints();
    level.mapcenter = maps\mp\gametypes\_spawnlogic::findboxcenter( level.spawnmins, level.spawnmaxs );
    setmapcenter( level.mapcenter );

    // ⚠⚠ THE REASON DOGS SPAWNED BUT NEVER MOVED.
    // _dogs.gsc's own loops open with `if ( level.dog_abort )`, and that field is ONLY ever
    // initialised inside dog_manager_spawn_dogs() -- the manager we deliberately bypass (it
    // sets an entity owner we cannot clear without a dev-only builtin). On this build an
    // undefined field in a conditional is a runtime error that silently kills the thread, so
    // every dog's patrol loop died on its first iteration and the dog stood at its spawn node
    // forever. Initialise it here and keep it false for the whole match.
    level.dog_abort = 0;

    if ( !isdefined( level.numgametypereservedobjectives ) )
        level.numgametypereservedobjectives = 0;

    if ( !isdefined( level.releasedobjectives ) )
        level.releasedobjectives = [];

    thread surv_lock_teams_global();
    thread surv_enforce_player_cap();

    // ⛔ do NOT touch fog/lighting at level load. The map already ships its own lit state, and
    // firing an 18-arg setvolfog() from onstartgametype was one of two new load-time engine
    // calls in the build that hard-crashed during map load. Atmosphere is a COMBAT-phase
    // effect; the first transition happens at wave 1, not here.

    thread surv_wave_director();
    thread surv_all_down_watcher();
    thread surv_revive_game_end_cleanup();
}

surv_noforfeit( team )
{
    // survival never ends on forfeit
}

// -------------------------------------------------------------------------------------
// SPAWN HOOKS
// -------------------------------------------------------------------------------------
// _globallogic_spawn.gsc calls onspawnplayerunified() with 0 args, or onspawnplayer(bool)
// with 1. These hooks are also what ACTUALLY spawns the player -- omitting the spawn call
// means never spawning.
surv_onspawn_unified()
{
    self surv_force_allies_team();
    maps\mp\gametypes\_spawning::onspawnplayer_unified();
    self surv_force_allies_team();
    self surv_player_setup();
}

surv_onspawn( predictedspawn )
{
    self surv_force_allies_team();
    spawnpoints = maps\mp\gametypes\_spawnlogic::getteamspawnpoints( self.pers["team"] );
    spawnpoint  = maps\mp\gametypes\_spawnlogic::getspawnpoint_dm( spawnpoints );

    if ( predictedspawn )
        self predictspawnpoint( spawnpoint.origin, spawnpoint.angles );
    else
    {
        self spawn( spawnpoint.origin, spawnpoint.angles, "dm" );
        self surv_force_allies_team();
        self surv_player_setup();
    }
}

surv_player_setup()
{
    if ( self is_bot() )
        return;

    if ( level.surv.custom_audio )
    {
        self.underscorechance = 0;
        if ( !isdefined( self.surv_operational_started ) )
        {
            self.surv_operational_started = 1;
            self thread surv_operational_start();
        }
    }

    if ( !isdefined( self.money ) )
        self.money = level.surv.start_money;

    // ⛔ our spawn path never calls _globallogic_spawn::spawnclient(), which is where the
    // stock game threads killstreakwaiter() -- the watcher that turns "switched to a
    // killstreak weapon" into an actual killstreak. Without it only plain guns ever worked.
    if ( !isdefined( self.surv_ks_watch ) )
    {
        self.surv_ks_watch = 1;

        if ( !isdefined( self.pers["killstreaks"] ) )
            self.pers["killstreaks"] = [];

        if ( !isdefined( self.pers["killstreak_has_been_used"] ) )
            self.pers["killstreak_has_been_used"] = [];

        if ( !isdefined( self.pers["killstreak_unique_id"] ) )
            self.pers["killstreak_unique_id"] = [];

        if ( !isdefined( self.pers["killstreak_ammo_count"] ) )
            self.pers["killstreak_ammo_count"] = [];

        if ( !isdefined( self.lastnonkillstreakweapon ) )
            self.lastnonkillstreakweapon = "none";

        self thread maps\mp\killstreaks\_killstreaks::killstreakwaiter();
    }

    self surv_sync_scoreboard();

    if ( isdefined( self.pers["kills"] ) )
        self.kills = self.pers["kills"];

    if ( !isdefined( self.surv_perks ) )
        self.surv_perks = [];

    if ( !isdefined( self.surv_pro_perks ) )
        self.surv_pro_perks = [];

    if ( !isdefined( self.surv_armor ) )
    {
        self.surv_armor  = 0;
        self.surv_plates = 0;
    }

    self.maxhealth = level.surv.player_health;
    self.health    = self.maxhealth;

    self thread surv_player_model();
    self surv_apply_perks();
    self thread surv_init_hud();
    self thread surv_lock_team();

    if ( !isdefined( self.surv_c4_secret_watch_started ) )
    {
        self.surv_c4_secret_watch_started = 1;
        self thread surv_c4_secret_watch();
    }

    if ( !isdefined( self.surv_doubletap_watch_started ) )
    {
        self.surv_doubletap_watch_started = 1;
        self thread surv_doubletap_pro_watch();
    }

    if ( !isdefined( self.surv_pap_hud_watch_started ) )
    {
        self.surv_pap_hud_watch_started = 1;
        self thread surv_pap_hud_watch();
    }

    if ( !isdefined( self.surv_pap_bolt_watch_started ) )
    {
        self.surv_pap_bolt_watch_started = 1;
        self thread surv_pap_bolt_watch();
    }

    if ( !isdefined( self.surv_pap_shot_watch_started ) )
    {
        self.surv_pap_shot_watch_started = 1;
        self thread surv_pap_shot_watch();
    }

}

surv_player_model()
{
    self endon( "disconnect" );
    self endon( "death" );
    // Match the proven CDC test: apply after stock class/loadout setup finishes.
    self waittill( "spawned_player" );
    wait 0.2;
    self setmodel( "c_zom_player_cdc_fb" );
    self setviewmodel( "c_zom_hazmat_viewhands_light" );
}

// ⚠ MUST be level.givecustomloadout, NOT a spawn hook. _globallogic_spawn.gsc runs
// _class::giveloadout() AFTER our spawn hooks and that starts with takeallweapons(), so
// anything handed out earlier is wiped. _class.gsc calls level.givecustomloadout() (0
// args, on the player) at the END and uses the RETURNED weapon as the spawn weapon.
surv_give_loadout()
{
    if ( self is_bot() )
    {
        self takeweapon( "knife_mp" );
        self takeweapon( "knife_held_mp" );
        return undefined;
    }

    self takeallweapons();
    self giveweapon( "knife_mp" );
    // perksEnabled must be on for RADIO purchases, but create-a-class perks must still never
    // leak into Survival. Clear whatever _class applied, then restore only this player's list.
    self clearperks();
    self surv_apply_perks();

    // no earned streaks -- see the note in surv_onstart(). Clearing the selection array
    // here (this runs at the END of _class::giveloadout, on every spawn) means
    // givekillstreakforstreak() has nothing to match no matter what the class data says.
    self.killstreak = [];

    // design: start with a pistol only. tac45_mp does NOT exist on this build.
    startweapon = "fnp45_mp";

    if ( isdefined( self.surv_weapon ) )
        startweapon = self.surv_weapon;   // whatever the cache/vendor last gave them

    // The radio reward expands inventory instead of replacing a normal slot. Restore the
    // actual rewarded inventory on revive, including subsequent cache/attachment/PAP swaps.
    if ( isdefined( self.surv_radio_loadout ) && self.surv_radio_loadout.size > 0 )
    {
        foreach ( weapon in self.surv_radio_loadout )
        {
            key = surv_pap_key( weapon );
            if ( key != "" && key != "raygun_mark2_mp" && isdefined( self.surv_pap_tier )
                 && isdefined( self.surv_pap_tier[key] ) )
                self giveweapon( weapon, 0, level.surv.pap_camos[self.surv_pap_tier[key] - 1] );
            else
                self giveweapon( weapon );
        }
        if ( !self hasweapon( startweapon ) )
            startweapon = self.surv_radio_loadout[0];
        self setspawnweapon( startweapon );
        return startweapon;
    }

    papkey = surv_pap_key( startweapon );

    if ( papkey == "raygun_mark2_mp" )
        self giveweapon( startweapon );
    else if ( papkey != "" && isdefined( self.surv_pap_tier ) && isdefined( self.surv_pap_tier[papkey] ) )
        self giveweapon( startweapon, 0, level.surv.pap_camos[self.surv_pap_tier[papkey] - 1] );
    else
        self giveweapon( startweapon );

    self setspawnweapon( startweapon );

    if ( isdefined( self.surv_sidearm ) && self.surv_sidearm != startweapon )
    {
        sidekey = surv_pap_key( self.surv_sidearm );

        if ( sidekey == "raygun_mark2_mp" )
            self giveweapon( self.surv_sidearm );
        else if ( sidekey != "" && isdefined( self.surv_pap_tier ) && isdefined( self.surv_pap_tier[sidekey] ) )
            self giveweapon( self.surv_sidearm, 0, level.surv.pap_camos[self.surv_pap_tier[sidekey] - 1] );
        else
            self giveweapon( self.surv_sidearm );
    }

    return startweapon;
}

// -------------------------------------------------------------------------------------
// TEAMS  --  humans locked to allies, hard cap of 4
// -------------------------------------------------------------------------------------
surv_lock_team()
{
    self endon( "disconnect" );

    for ( ;; )
    {
        if ( !( isdefined( self.surv_forced_spectator ) && self.surv_forced_spectator )
             && ( !isdefined( self.pers["team"] ) || self.pers["team"] != "allies"
                  || !isdefined( self.team ) || self.team != "allies"
                  || !isdefined( self.sessionteam ) || self.sessionteam != "allies" ) )
        {
            self surv_force_allies_team();
        }

        wait 0.25;
    }
}

// Stock spawnplayer() snapshots self.team into sessionteam. Repairing only pers["team"] after
// death therefore leaves the live entity on Axis until another stock team transition happens.
// Keep all three authoritative representations synchronized on every Survival spawn path.
surv_force_allies_team()
{
    if ( self is_bot()
         || ( isdefined( self.surv_forced_spectator ) && self.surv_forced_spectator ) )
        return;

    self.pers["team"] = "allies";
    self.team = "allies";
    self.sessionteam = "allies";
    self.pers["needteam"] = undefined;
}

// The gate is level.allow_teamchange, a STRING compared == "1". _serversettings.gsc forces
// it back to "1" for private/offline matches -- which is exactly how survival runs -- and
// its init() is THREADED, so a single assignment loses the race. Keep both the script gate and
// UI dvar closed for the entire match. The retired boss-bot path opens the script gate only
// around its programmatic spawn, while the player-facing UI dvar remains closed.
surv_lock_teams_global()
{
    level endon( "game_ended" );

    for ( ;; )
    {
        level.allow_teamchange = "0";
        setdvar( "ui_allow_teamchange", "0" );
        wait 0.5;
    }
}

surv_enforce_player_cap()
{
    level endon( "game_ended" );

    for ( ;; )
    {
        wait 3;
        n = 0;

        foreach ( p in level.players )
        {
            if ( !isdefined( p ) || !isplayer( p ) || p is_bot() )
                continue;

            n++;

            if ( n > level.surv.max_players )
            {
                p iprintlnbold( "^1SURVIVAL IS " + level.surv.max_players + " PLAYERS MAX" );
                p.surv_forced_spectator = 1;
                p.pers["team"] = "spectator";
                p notify( "menuresponse", game["menu_team"], "spectator" );
            }
        }
    }
}

// -------------------------------------------------------------------------------------
// MONEY + HUD
// -------------------------------------------------------------------------------------
surv_init_hud()
{
    if ( isdefined( self.surv_hud_cd ) )
    {
        self surv_update_hud();
        return;
    }

    self.surv_wave_intro = 0;

    self.surv_hud_armor = self createicon( "tier1_hud_ub", 35, 35 );
    self.surv_hud_armor setpoint( "TOPRIGHT", "TOPRIGHT", -2, 72 );
    self.surv_hud_armor.sort = 4;
    self.surv_hud_armor.alpha = 0;

    // Five fixed icon slots replace the old combined perk-name string. The active subset is
    // recentered after every purchase and remains in acquisition order; Pro upgrades swap the
    // material in the same slot rather than consuming another HUD element.
    self.surv_hud_perks = [];

    for ( perk_hud_i = 0; perk_hud_i < 5; perk_hud_i++ )
    {
        perk_hud = self createicon( "jugg_ub", 40, 40 );
        perk_hud setpoint( "BOTTOM", "BOTTOM", 0, 5 );
        perk_hud.sort = 3;
        perk_hud.alpha = 0;
        self.surv_hud_perks[perk_hud_i] = perk_hud;
    }

    // One bounded-text element: only the four constant tier strings ever reach settext().
    self.surv_hud_pap = self createfontstring( "small", 1.15 );
    // _hud_util requires BOTTOM_RIGHT; BOTTOMRIGHT falls through to its CENTER default.
    pap_y = -46;

    // The Wii U safe area puts the shared offset too low against its ammo widget.
    // Preserve the approved PC position and lift only Wii U.
    if ( isdefined( level.wiiu ) && level.wiiu )
        pap_y = -70;

    self.surv_hud_pap setpoint( "BOTTOM_RIGHT", "BOTTOM_RIGHT", -18, pap_y );
    self.surv_hud_pap.color = ( 1, 0.75, 0.2 );
    self.surv_hud_pap.alpha = 0;

    // Station prompt -- replaces the removed "capture crate" hint string. Driven by
    // res::surv_vendor_prompt(); bounded text, so it costs one configstring per station.
    // Plain white/gold text with no backing panel, plus the real USE button glyph.
    // [{+activate}] is the token this build's own strings use
    // ("Hold ^3[{+activate}]^7 to use" in en_patch_loc_mp).
    // This stays invisible for ordinary prompts and becomes the moving menu selection bar.
    self.surv_hud_prompt_bg = self createicon( "black", 360, 26 );
    self.surv_hud_prompt_bg setpoint( "BOTTOM", "BOTTOM", 0, -80 );
    self.surv_hud_prompt_bg.alpha = 0;
    self.surv_hud_prompt_bg.sort = 1;
    self.surv_hud_prompt_bg.hidewheninmenu = 1;

    self.surv_hud_prompt = self createfontstring( "default", 1.3 );
    self.surv_hud_prompt setpoint( "BOTTOM", "BOTTOM", 0, -84 );
    self.surv_hud_prompt.color = ( 1, 1, 1 );
    self.surv_hud_prompt.sort = 2;
    self.surv_hud_prompt.hidewheninmenu = 1;
    self.surv_hud_prompt.alpha = 0;

    // ⛔ HUD ELEMENT CAP: with the shop open, elements past ~21 per player are silently
    // never created (menu rows 4+ and the footer went missing). The hardpoint readout
    // therefore REUSES the wave-countdown pair below instead of owning two elements.

    // NEXT-WAVE COUNTDOWN. Its own element in the big HUD font rather than a notifymessage
    // banner: the banner only fired at 10/5/3, could not tick, and each "NEXT WAVE IN n"
    // string burned a configstring. This is a VALUE element, so the count is free.
    self.surv_hud_cd = self createfontstring( "hudbig", 1.9 );
    self.surv_hud_cd setpoint( "CENTER", "CENTER", 0, -220 );
    self.surv_hud_cd.color = ( 1, 0.85, 0.35 );
    self.surv_hud_cd.label = &"";
    self.surv_hud_cd.alpha = 0;

    self.surv_hud_cd_lbl = self createfontstring( "small", 1.15 );
    self.surv_hud_cd_lbl setpoint( "CENTER", "CENTER", 0, -246 );
    self.surv_hud_cd_lbl.color = ( 0.75, 0.75, 0.75 );
    self.surv_hud_cd_lbl.alpha = 0;
    self.surv_hud_cd_lbl settext( "NEXT WAVE" );      // static, one configstring

    // ONE menu per player, built here once and refilled by every station (see surv_menu_open).
    // Six rows lets Supplies and Radio show their complete catalogues without scrolling.
    self.surv_menu = self surv_menu_create( 6 );

    self thread surv_vendor_prompt();

    self surv_update_hud();

    // No full-screen haze element. Atmosphere is renderer-driven so the scene stays clear.
}

surv_update_hud()
{
    if ( !isdefined( self.surv_hud_cd ) )
        return;

    if ( level.surv.game_over )
        return;

    // ⭐⭐ CONFIGSTRING DISCIPLINE -- this is what caused
    //        G_FindConfigstringIndex: overflow (488): 'WAVE 2 CLEAR'
    // settext() allocates ONE CONFIGSTRING PER UNIQUE STRING and never frees it. Identical
    // strings reuse their slot, so REPEATS are free -- but a value that keeps taking NEW
    // values mints a new slot every time. This function ran on every kill and every money
    // change while building "$" + money, "... n LEFT" and "[p%]", so the ~488-slot pool was
    // exhausted within a couple of waves and the next string to ask for one -- the wave-clear
    // banner -- took the blame for a leak it had nothing to do with.
    //
    //     UNBOUNDED (money and hostiles left) -> scoreboard/Lua values, costs nothing
    //     BOUNDED   (wave captions and perk combinations) -> fixed strings only
    //
    // ⛔ Never settext() a string with a running number in it.
    if ( isdefined( self.surv_armor ) && self.surv_armor > 0 )
    {
        armor_max = 75 * ( self.surv_armor + 1 );
        armor_step = int( ( self.surv_plates * 10 + armor_max - 1 ) / armor_max );
        armor_alpha = 0.2 + 0.08 * armor_step;
        armor_shader = "tier1_hud_ub";

        if ( self.surv_armor == 2 )
            armor_shader = "tier2_hud_ub";
        else if ( self.surv_armor >= 3 )
            armor_shader = "tier3_hud_ub";

        self.surv_hud_armor setshader( armor_shader, 35, 35 );
        self.surv_hud_armor.alpha = armor_alpha;
    }
    else
        self.surv_hud_armor.alpha = 0;

    self surv_update_perk_hud();
}

surv_update_perk_hud()
{
    if ( !isdefined( self.surv_hud_perks ) )
        return;

    foreach ( perk_hud in self.surv_hud_perks )
        perk_hud.alpha = 0;

    if ( !isdefined( self.surv_perks ) || self.surv_perks.size <= 0 )
        return;

    perk_count = self.surv_perks.size;

    if ( perk_count > self.surv_hud_perks.size )
        perk_count = self.surv_hud_perks.size;

    perk_spacing = 44;
    perk_start_x = 0 - ( ( perk_count - 1 ) * perk_spacing ) / 2;

    for ( perk_i = 0; perk_i < perk_count; perk_i++ )
    {
        perk_label = self.surv_perks[perk_i];
        perk_shader = surv_perk_hud_shader( perk_label, self surv_has_pro_perk( perk_label ) );
        perk_hud = self.surv_hud_perks[perk_i];
        perk_hud setshader( perk_shader, 40, 40 );
        perk_hud setpoint( "BOTTOM", "BOTTOM", perk_start_x + perk_i * perk_spacing, 5 );
        perk_hud.alpha = 1;
    }
}

surv_perk_hud_shader( label, pro )
{
    if ( label == "JUGGERNOG" )
    {
        if ( pro )
            return "jugg_pro_ub";

        return "jugg_ub";
    }

    if ( label == "SPEED COLA" )
    {
        if ( pro )
            return "speed_cola_pro_ub";

        return "speed_cola_ub";
    }

    if ( label == "STAMIN-UP" )
    {
        if ( pro )
            return "stammin_up_pro_ub";

        return "stammin_up_ub";
    }

    if ( label == "QUICK REVIVE" )
    {
        if ( pro )
            return "quick_revive_pro_ub";

        return "quick_revive_ub";
    }

    if ( pro )
        return "double_tap_pro_ub";

    return "double_tap_ub";
}

surv_pap_key( weapon )
{
    if ( !isdefined( weapon ) || weapon == "" || weapon == "none" )
        return "";

    base = strtok( weapon, "+" )[0];
    // Akimbo is a separate stock weapon asset, but retains the single pistol's personal tier.
    if ( issubstr( base, "_dw_mp" ) )
        return strtok( base, "_" )[0] + "_mp";
    // Both native Mark II variants share this player's tier, never a global weapon tier.
    if ( base == "raygun_mark2_upgraded_mp" )
        return "raygun_mark2_mp";
    return base;
}

surv_update_pap_hud( weapon )
{
    if ( !isdefined( self.surv_hud_pap ) )
        return;

    key = surv_pap_key( weapon );

    if ( key == "" || !isdefined( self.surv_pap_tier ) || !isdefined( self.surv_pap_tier[key] ) )
    {
        self.surv_hud_pap.alpha = 0;
        return;
    }

    tier = self.surv_pap_tier[key];
    explosive = surv_pap_explosive_ready( weapon );

    self.surv_hud_pap.color = ( 1, 0.75, 0.2 );

    if ( explosive )
        self.surv_hud_pap.color = ( 1, 0.12, 0.08 );

    // Keep the original four constant strings. Color is an element property, so the red
    // explosive state does not consume four more permanent configstrings.
    if ( tier == 1 )
        self.surv_hud_pap settext( "TIER 1" );
    else if ( tier == 2 )
        self.surv_hud_pap settext( "TIER 2" );
    else if ( tier == 3 )
        self.surv_hud_pap settext( "TIER 3" );
    else if ( tier == 4 )
        self.surv_hud_pap settext( "TIER 4" );
    else
    {
        self.surv_hud_pap.alpha = 0;
        return;
    }

    self.surv_hud_pap.alpha = 1;
}

surv_pap_hud_watch()
{
    self endon( "disconnect" );
    level endon( "game_ended" );
    last = "";

    for ( ;; )
    {
        if ( !isdefined( self.surv_hud_pap ) )
        {
            wait 0.1;
            continue;
        }

        weapon = self getcurrentweapon();

        if ( !isdefined( weapon ) )
            weapon = "";

        if ( weapon != last )
        {
            last = weapon;
            self surv_update_pap_hud( weapon );
        }

        wait 0.1;
    }
}

surv_pap_tier_for_weapon( weapon )
{
    key = surv_pap_key( weapon );

    if ( key == "" || !isdefined( self.surv_pap_tier ) || !isdefined( self.surv_pap_tier[key] ) )
        return 0;

    return self.surv_pap_tier[key];
}

surv_pap_ref_in_list( ref, refs )
{
    foreach ( candidate in strtok( refs, " " ) )
    {
        if ( candidate == ref )
            return true;
    }

    return false;
}

surv_pap_explosive_ready( weapon )
{
    if ( !isdefined( weapon ) )
        return false;

    base = surv_pap_key( weapon );

    if ( !surv_pap_ref_in_list( base, level.surv.pap_explosive_weapons ) )
        return false;

    // Survival always represents a fitted attachment in the weapon ref. Put that proven
    // check first so it short-circuits on Wii U; retain the stock builtin only as a fallback
    // and import-table compatibility link for externally supplied weapon variants.
    return issubstr( weapon, "+steadyaim" ) || weaponhasattachment( weapon, "steadyaim" );
}

// The crossbow is emitted through grenade_fire as explosive_bolt_mp. Capturing that real
// entity preserves the physical bolt's actual landing point; an eye trace would be wrong for
// arcing shots and moving targets.
surv_pap_bolt_watch()
{
    self endon( "disconnect" );
    level endon( "game_ended" );

    for ( ;; )
    {
        self waittill( "grenade_fire", bolt, fired_weapon );

        if ( fired_weapon != "explosive_bolt_mp" || !isdefined( bolt )
             || level.surv.phase != "combat" || level.surv.game_over )
            continue;

        held = self getcurrentweapon();
        tier = self surv_pap_tier_for_weapon( held );

        if ( tier <= 0 || !issubstr( surv_pap_key( held ), "crossbow" ) )
            continue;

        duration = 2.0;

        if ( tier == 2 )
            duration = 3.0;
        else if ( tier == 3 )
            duration = 4.0;
        else if ( tier >= 4 )
            duration = 4.5;

        // Disable the stock short fuse. This thread owns the one controlled detonation below.
        bolt makegrenadedud();
        // Level-owned so a shooter disconnecting cannot strand a dud bolt or distracted dogs.
        level thread surv_pap_track_lure_bolt( bolt, duration, self );
    }
}

surv_pap_track_lure_bolt( bolt, duration, owner )
{
    if ( !isdefined( bolt ) )
        return;

    last = bolt.origin;
    stable = 0;

    // Three low-motion samples identify a stuck bolt. Six seconds is a safety ceiling for a
    // pathological shot into open sky; the last real projectile origin remains authoritative.
    for ( i = 0; i < 120 && isdefined( bolt ); i++ )
    {
        wait 0.05;

        if ( !isdefined( bolt ) )
            return;

        pos = bolt.origin;
        speed = length( bolt getvelocity() );

        if ( speed < 20 || distance( pos, last ) < 0.75 )
            stable++;
        else
            stable = 0;

        last = pos;

        if ( stable >= 3 )
            break;
    }

    if ( !isdefined( bolt ) )
        return;

    pos = bolt.origin;
    marker = spawn( "script_model", pos );
    marker setmodel( "tag_origin" );

    level.surv.pap_lure_serial++;
    lure_id = level.surv.pap_lure_serial;
    level.surv.pap_lure_active = 1;
    end_time = gettime() + int( duration * 1000 );
    next_fx = 0;

    while ( gettime() < end_time && level.surv.phase == "combat" && !level.surv.game_over )
    {
        // A fresh node lookup lets a bolt stuck to a moving actor establish the hit location
        // once, while newly spawned dogs are picked up by this repeated all-dog sweep.
        node = getnearestnode( pos );

        foreach ( dog in getentarray( "attack_dog", "targetname" ) )
        {
            if ( !isdefined( dog ) || !isalive( dog ) )
                continue;

            if ( !isdefined( dog.surv_lure_id ) || dog.surv_lure_id != lure_id )
            {
                dog notify( "surv_pap_lure" );

                if ( isdefined( dog.enemy ) )
                    dog clearentitytarget();

                dog.ignoreall = 1;
                dog.goalradius = 28;
                dog.surv_lure_id = lure_id;
            }

            if ( isdefined( node ) )
                dog setgoalnode( node );
        }

        if ( gettime() >= next_fx )
        {
            next_fx = gettime() + 500;
            playfx( level.surv.fx_zap, pos + ( 0, 0, 6 ) );
            playsoundatposition( "wpn_taser_mine_zap", pos );
        }

        wait 0.25;
    }

    // Never carry a delayed blast into the buy phase or game-over cleanup.
    if ( level.surv.phase == "combat" && !level.surv.game_over )
    {
        playfx( level.surv.fx_explode, pos + ( 0, 0, 6 ) );
        playsoundatposition( "wpn_grenade_explode", pos );
        earthquake( 0.3, 0.6, pos, 500 );
        attacker = undefined;

        if ( isdefined( owner ) && isplayer( owner ) )
            attacker = owner;

        marker radiusdamage( pos + ( 0, 0, 6 ), 165, 120, 30, attacker,
                             "MOD_EXPLOSIVE", "explosive_bolt_mp" );
    }

    if ( isdefined( bolt ) )
        bolt delete();

    if ( isdefined( marker ) )
        marker delete();

    // Only the newest overlapping lure may release the pack. An older bolt still explodes,
    // but cannot steal dogs away from a newer bolt or start duplicate hunt threads.
    if ( level.surv.pap_lure_serial == lure_id )
    {
        level.surv.pap_lure_active = 0;

        if ( !level.surv.game_over )
        {
            foreach ( dog in getentarray( "attack_dog", "targetname" ) )
            {
                if ( !isdefined( dog ) || !isalive( dog )
                     || !isdefined( dog.surv_lure_id ) || dog.surv_lure_id != lure_id )
                    continue;

                dog.surv_lure_id = 0;
                dog.ignoreall = 0;

                if ( isdefined( dog.enemy ) )
                    dog clearentitytarget();

                dog thread surv_dog_hunt();
            }

            level surv_refresh_dog_targets();
        }
    }
}

// weapon_fired does not pass a reliable weapon argument in T6 MP. Read the player's current
// weapon after the event, then use the stock hitscan trace pattern to provide scenery impacts.
// Actor damage calls the same dispatcher as a fallback; the shared clocks suppress duplicates.
surv_pap_shot_watch()
{
    self endon( "disconnect" );
    level endon( "game_ended" );

    for ( ;; )
    {
        self waittill( "weapon_fired" );

        if ( !isalive( self ) || level.surv.game_over )
            continue;

        weapon = self getcurrentweapon();

        if ( self surv_pap_tier_for_weapon( weapon ) <= 0 )
            continue;

        explosive = surv_pap_explosive_ready( weapon );

        if ( !explosive )
            continue;

        start = self geteye();
        trace = bullettrace( start, start + anglestoforward( self getplayerangles() ) * 100000, 1, self );
        self surv_pap_impact_effect( weapon, trace["position"] );
    }
}

surv_pap_impact_effect( weapon, impact )
{
    if ( !isdefined( weapon ) || !isdefined( impact ) || !isalive( self )
         || level.surv.game_over )
        return;

    // Lift world FX out of the surface/dog volume so they cannot be occluded at the trace point.
    impact += ( 0, 0, 6 );

    explosive = surv_pap_explosive_ready( weapon );

    if ( explosive && ( !isdefined( self.surv_pap_blast_next )
                        || gettime() >= self.surv_pap_blast_next ) )
    {
        self.surv_pap_blast_next = gettime() + level.surv.pap_explosive_interval;
        level thread surv_pap_round_blast( impact, self );
    }

}

surv_pap_round_blast( pos, owner )
{
    if ( !isdefined( owner ) || !isplayer( owner ) || level.surv.game_over )
        return;

    blast = spawn( "script_model", pos );
    blast setmodel( "tag_origin" );
    playfx( level.surv.fx_explode, pos );
    playsoundatposition( "wpn_grenade_explode", pos );
    blast radiusdamage( pos, 135, 85, 20, owner, "MOD_EXPLOSIVE", "explosive_bolt_mp" );
    blast delete();
}

surv_give_money( amount )
{
    if ( !isplayer( self ) || self is_bot() )
        return;

    if ( !isdefined( self.money ) )
        self.money = 0;

    self.money += amount;
    self surv_sync_scoreboard();
    self surv_update_hud();
}

// Preserve the stock scoring path and its existing +points HUD element, but make the stock
// killed_dog event itself worth 100 while Double Points is active. Survival reasserts current
// cash into the scoreboard after the actor callback, so this affects the popup—not cash twice.
surv_onplayerscore( event, player, victim )
{
    score = maps\mp\gametypes\_rank::getscoreinfovalue( event );
    assert( isdefined( score ) );

    if ( event == "killed_dog" && level.surv.double_points_left > 0 )
        score *= 2;

    [[ level._setplayerscore ]]( player, player.pers["score"] + score );
}

surv_try_spend( amount )
{
    if ( !isdefined( self.money ) || self.money < amount )
        return false;

    self.money -= amount;
    self surv_sync_scoreboard();
    self surv_update_hud();
    return true;
}

// Scoreboard Score is the player's spendable balance, not lifetime earnings. The stock setter
// updates the networked scoreboard value without running a score event or awarding a streak.
surv_sync_scoreboard()
{
    if ( !isplayer( self ) || self is_bot() || !isdefined( self.money ) )
        return;

    [[ level._setplayerscore ]]( self, self.money );

    // _setplayerscore() deliberately returns early when pers["score"] already matches. That is
    // normally safe, but Survival's money persists independently through respawns and the
    // networked entity field can still be stale. Reassert both fields for scoreboard replication.
    self.pers["score"] = self.money;
    self.score = self.money;

}

surv_all_hud_update()
{
    enemies_left = 0;

    if ( level.surv.phase == "combat" && level.surv.wave_quota > 0 )
    {
        enemies_left = level.surv.wave_quota - level.surv.wave_kills;

        if ( enemies_left < 0 )
            enemies_left = 0;
    }

    // Keep team scores independent from the HUD. The scoreboard must never display the
    // remaining-dog count as an opposing-team score.
    setdvar( "ui_surv_enemies_left", enemies_left );

    foreach ( p in level.players )
    {
        if ( !isdefined( p ) || !isplayer( p ) || p is_bot() )
            continue;

        p surv_update_hud();
    }
}

// -------------------------------------------------------------------------------------
// WAVE DIRECTOR
// -------------------------------------------------------------------------------------
// Design contract:
//     wave_quota    total enemies this wave
//     wave_spawned  how many have been created so far
//     wave_kills    how many have died
// Hold `active_cap` alive, spawn replacements until wave_spawned == quota, then stop.
// The wave ends when wave_kills >= wave_quota AND every boss is dead.
// ⭐ The schedule is decided ONCE per special round and then remembered, so that the buy-phase
// preview and the wave itself always agree -- a fresh random roll in each place would let the
// preview promise a storm and the wave deliver something else.
surv_special_for( wave )
{
    if ( !isdefined( level.surv.special_plan ) )
        level.surv.special_plan = [];

    if ( isdefined( level.surv.special_plan[wave] ) )
        return level.surv.special_plan[wave];

    // schedule the first special round, then each next one 4-6 waves later
    if ( level.surv.special_next <= 0 )
        level.surv.special_next = randomintrange( level.surv.special_min_gap,
                                                  level.surv.special_max_gap + 1 );

    if ( wave < level.surv.special_next )
    {
        level.surv.special_plan[wave] = "";
        return "";
    }

    pick = level.surv.special_types[ randomint( level.surv.special_types.size ) ];

    // avoid the same type twice running
    if ( isdefined( level.surv.special_last ) && level.surv.special_types.size > 1 )
    {
        tries = 0;

        while ( pick == level.surv.special_last && tries < 8 )
        {
            pick = level.surv.special_types[ randomint( level.surv.special_types.size ) ];
            tries++;
        }
    }

    level.surv.special_last = pick;
    level.surv.special_plan[wave] = pick;
    level.surv.special_next = wave + randomintrange( level.surv.special_min_gap,
                                                     level.surv.special_max_gap + 1 );
    return pick;
}

// Dramatic preview during the buy phase: the sky answers before the wave arrives.
surv_preview_next( wave )
{
    level endon( "game_ended" );

    nxt = surv_special_for( wave );

    if ( nxt == "" )
        return;

    wait 4;

    surv_play_2d( level.surv.snd_thunder_far );
    wait 1.6;
    surv_play_2d( level.surv.snd_thunder );

    foreach ( p in level.players )
    {
        if ( !isdefined( p ) || !isplayer( p ) || p is_bot() )
            continue;

        p playlocalsound( level.surv.snd_countdown );
        earthquake( 0.35, 1.6, p.origin, 800 );

    }

    if ( nxt == "volatile" )
        surv_announce( "THE AIR SMELLS OF FUEL", "NEXT WAVE: VOLATILE", ( 1, 0.45, 0.1 ) );
    else if ( nxt == "storm" )
        surv_announce( "THE STORM IS COMING", "NEXT WAVE: CHARGED DOGS", ( 0.55, 0.75, 1 ) );
}

surv_wave_director()
{
    level endon( "game_ended" );

    maps\mp\bots\_bot::bot_wait_for_host();
    wait level.surv.first_wave_delay;
    level.surv.play_start_time = gettime();

    if ( level.surv.enable_vendors )
        thread surv_vendor_init();

    surv_init_sites();

    // resolve the dog spawn nodes AFTER the grace period -- _dogs::init() is threaded from
    // _load.gsc and its findpath pass takes a moment, so asking too early sees an empty list
    surv_init_dog_spawns();

    // ---- OPENING BUY PHASE (map start, before wave 1) ---------------------------------
    // Same shape as the between-wave intermission: vendors up, phase = intermission so the
    // shop triggers accept USE, then the countdown. Without this the first wave started the
    // moment the map loaded and the starting money had nowhere to go.
    level.surv.phase = "intermission";
    thread surv_buy_atmosphere_reset( "" );

    if ( level.surv.enable_vendors )
        surv_vendors_show();

    surv_all_hud_update();
    surv_announce( "SURVIVE THE K9 HOARD", "", ( 1, 1, 1 ) );
    surv_intermission( level.surv.opening_buy_time );

    for ( wave = 1; !level.surv.game_over; wave++ )
    {
        level.surv.wave         = wave;
        level.surv.wave_kills   = 0;
        level.surv.wave_spawned = 0;
        level.surv.wave_quota   = surv_wave_quota( wave );
        level.surv.phase        = "combat";
        humans = surv_human_count();

        if ( humans < 1 )
            humans = 1;

        level.surv.powerup_score = 0;
        level.surv.powerup_increment = level.surv.powerup_drop_increment;
        level.surv.powerup_next = humans * level.surv.powerup_score_start
                                  + level.surv.powerup_drop_increment;
        level.surv.powerup_drops = 0;

        [[ level._setteamscore ]]( "allies", wave );
        [[ level._setteamscore ]]( "axis", 0 );

        surv_all_hud_update();

        foreach ( p in level.players )
        {
            if ( isdefined( p ) && isplayer( p ) && !p is_bot() )
                p.surv_hurt = 0;
        }

        thread surv_flawless_watch();
        thread surv_last_alive_watch();

        if ( level.surv.glitch_check )
            thread surv_glitch_watch();
        thread surv_last_dog_hunter();

        // ---- WAVE: vendors down, lights down, storm up -------------------------------
        surv_exfil_clear_offer( 1, 0 );

        if ( level.surv.enable_vendors )
            surv_vendors_hide();

        // ---- special wave? every Nth wave, rotating type ----------------------------
        level.surv.special = surv_special_for( wave );

        // the Pack-a-Punch only stays for the buy phase it landed in
        thread surv_pap_depart();
        surv_fx_sweep();

        // downed players come back free at the start of every wave
        surv_revive_all_down();

        if ( level.surv.special == "volatile" )
            surv_announce( "VOLATILE WAVE", "THEY EXPLODE WHEN THEY DIE", ( 1, 0.45, 0.1 ) );
        else if ( level.surv.special == "storm" )
            surv_announce( "STORM WAVE", "THE DOGS ARE CHARGED", ( 0.55, 0.75, 1 ) );
        else
        {
            foreach ( p in level.players )
            {
                if ( isdefined( p ) && isplayer( p ) && !p is_bot() )
                    p thread surv_wave_start_readout();
            }
        }

        if ( level.surv.special != "" )
        {
            // These cues affect the whole squad: the stock dogs callout and brief radio traffic
            // are global, while each heartbeat is local so it follows the listener rather than
            // appearing to come from the map origin.
            maps\mp\gametypes\_globallogic_audio::leaderdialog( "dogs_mp_enemy_start", "allies" );
            surv_play_2d( level.surv.snd_radio );

        }

        if ( !level.surv.custom_audio )
            surv_play_2d( level.surv.snd_wave_start );

        // ⭐ COMBAT MUSIC -- through the MUSIC SYSTEM, not playlocalsound.
        // ⚠ playlocalsound( "mus_suspense_01" ) produced silence, and the zones say why:
        // there is not a single mus_* alias in the map zone. Music is not a 2D sound effect
        // on this engine -- it is a client music STATE driven by
        // _globallogic_audio::set_music_on_player -> _music::setmusicstate ->
        // setclientsysstate( "musicCmd", state ). That is how every genuine game["music"]
        // entry is played (_globallogic.gsc:1184 does exactly this for the victory stinger).
        if ( level.surv.special != "" )
            level.surv.current_wave_music = level.surv.mus_wave[randomint( level.surv.mus_wave.size )];
        else
            level.surv.current_wave_music = level.surv.mus_wave[( wave - 1 ) % level.surv.mus_wave.size];

        if ( level.surv.custom_audio )
        {
            if ( level.surv.special != "" )
                surv_custom_track( "ub_round_start" );
            else
                surv_custom_track( "ub_preparation_before_the_hunt" );
        }
        else
            surv_music( level.surv.current_wave_music );
        thread surv_atmosphere_ramp( 1, level.surv.transition_time, level.surv.special );

        if ( level.surv.enable_ambience )
            thread surv_combat_ambience();

        if ( level.surv.special == "storm" )
            thread surv_storm_wave();

        if ( level.surv.enable_mist )
            thread surv_mist_wave();

        thread surv_hardpoint_wave( wave );
        surv_spawn_wave_radio();

        cap = surv_active_cap();

        // let the storm roll in before anything comes at the players
        wait level.surv.wave_spawn_delay;

        release = surv_dog_release_plan();
        next_release = gettime();
        next_hud = gettime();

        while ( !level.surv.game_over )
        {
            if ( level.surv.wave_kills >= level.surv.wave_quota )
                break;

            live = surv_count_dogs();

            if ( level.surv.wave_spawned < level.surv.wave_quota && live < cap
                 && gettime() >= next_release )
            {
                if ( release.left == 0 )
                {
                    release.node = surv_dog_release_node( release.node );
                    release.left = release.batch;
                }

                if ( surv_spawn_dog( wave, release.node ) )
                {
                    level.surv.wave_spawned++;
                    release.left--;
                    next_release = gettime() + release.spacing;

                    if ( release.left == 0 )
                        next_release = gettime() + release.gap;
                }
                else
                    next_release = gettime() + 500;
            }

            // Faster spawn scheduling must not increase HUD/configstring traffic.
            if ( gettime() >= next_hud )
            {
                surv_all_hud_update();
                next_hud = gettime() + 750;
            }
            wait 0.15;
        }

        if ( level.surv.game_over )
            break;

        // ---- WAVE COMPLETE ----------------------------------------------------------
        level.surv.completed_waves = wave;
        level.surv.phase = "intermission";
        surv_clear_wave_radio();
        surv_clear_enemies();

        bonus = wave * level.surv.reward_wave_mult;

        foreach ( p in level.players )
        {
            if ( !isdefined( p ) || !isplayer( p ) || p is_bot() )
                continue;

            p surv_give_money( bonus );
        }

        foreach ( p in level.players )
        {
            if ( !isdefined( p ) || !isplayer( p ) || p is_bot() )
                continue;

            if ( isdefined( p.surv_hurt ) && !p.surv_hurt && isalive( p ) )
            {
                p surv_give_money( level.surv.reward_flawless );
                p iprintlnbold( "^2UNTOUCHED ^7+$" + level.surv.reward_flawless );
            }
        }

        surv_announce( "WAVE CLEAR", "", ( 0.4, 1, 0.5 ) );
        iprintln( "^7WAVE " + wave + " CLEAR:  ^2+$" + bonus );
        if ( level.surv.custom_audio )
        {
            if ( level.surv.special != "" )
                surv_custom_track( "ub_hostile_riff" );
            else
                surv_custom_track( "ub_distorted_riff" );
        }

        // Reserve spoken praise for five-wave milestones so the faction announcer never
        // becomes background noise during ordinary clears.
        if ( wave % 5 == 0 )
            maps\mp\gametypes\_globallogic_audio::leaderdialog( "round_success", "allies" );

        if ( !level.surv.custom_audio )
            surv_music( "UNDERSCORE" );
        level notify( "surv_wave_end" );

        thread surv_buy_atmosphere_reset( level.surv.special );

        if ( level.surv.enable_vendors )
            surv_vendors_show();

        thread surv_exfil_offer( wave );

        level.surv.special = "";

        // Pack-a-Punch: a meteor after every Nth wave, landing during this buy phase
        if ( wave >= level.surv.pap_every )
            thread surv_pap_meteor();      // every buy phase from this wave on

        thread surv_preview_next( wave + 1 );
        surv_intermission();
    }
}

// A grounded, sideways radio at one authored HQ site per combat wave. No new HUD elements,
// compass objectives or stock HQ capture logic: the shared USE prompt owns interaction.
surv_spawn_wave_radio()
{
    surv_clear_wave_radio();
    if ( level.surv.game_over || level.surv.radio_activations >= 4
         || level.surv.hq_spots.size == 0 )
        return;

    // Only collected sites are retired. Missed radios can return on a later wave.
    // Compare grounded positions so duplicate HQ entries cannot repeat the same site.
    available = [];
    foreach ( spot in level.surv.hq_spots )
    {
        ground = surv_ground( spot );
        used = 0;
        foreach ( collected in level.surv.radio_used_spots )
        {
            if ( distance( ground, collected ) < 96 )
            {
                used = 1;
                break;
            }
        }
        if ( !used )
            available[available.size] = ground;
    }
    if ( available.size == 0 )
        return;

    spot = available[ randomint( available.size ) ];
    radio = spawn( "script_model", spot );
    radio setmodel( "t6_wpn_uav_radio_world" );
    radio.angles = ( 0, randomint( 360 ), 90 );
    radio.type = "wave_radio";
    radio.prompt = "Press ^3[{+activate}]^7 to tune the radio";
    radio.surv_radio_used = 0;
    // Reuse the powerup's tracked green glow; no world-loop replay or extra HUD element.
    radio.surv_radio_glow = surv_attach_fx( radio, level.surv.fx_powerup_on, 0 );
    level.surv.wave_radio = radio;
}

surv_use_wave_radio( radio )
{
    // No wait before reservation: simultaneous USE presses count only one activation.
    if ( !isdefined( radio ) || !isdefined( level.surv.wave_radio )
         || radio != level.surv.wave_radio || radio.surv_radio_used
         || level.surv.phase != "combat" || level.surv.game_over || !isalive( self )
         || ( isdefined( self.surv_down ) && self.surv_down )
         || distance( self.origin, radio.origin ) >= 96 )
        return;

    radio.surv_radio_used = 1;
    level.surv.radio_used_spots[level.surv.radio_used_spots.size] = radio.origin;
    radio surv_clear_radio_glow();
    level.surv.radio_activations++;
    radio playsound( "fly_radio_on" );
    self iprintln( "^7Radio tuned: " + level.surv.radio_activations + "/4" );
    if ( !level.surv.radio_audio_active )
    {
        // Reserve the worker before yielding; another wave's collection queues behind it.
        level.surv.radio_audio_active = 1;
        level thread surv_radio_audio();
    }
}

surv_radio_audio()
{
    clips = [];
    clips[0] = "1_ee_dr_elena";
    clips[1] = "2_ee_bishop_warning_signs";
    clips[2] = "3_ee_fire_testing";
    clips[3] = "4_ee_destroy_the_relay";
    // Imported non-looping sound durations, plus a small scheduling/decode margin below.
    durations = [];
    durations[0] = 32.575;
    durations[1] = 29.526;
    durations[2] = 46.085;
    durations[3] = 39.962;

    // Match-owned, not player/radio-owned: death, disconnect and wave cleanup must not
    // abandon a recording or let the song jump ahead. Quick collections never overlap.
    while ( !level.surv.game_over
            && level.surv.radio_clips_played < level.surv.radio_activations )
    {
        index = level.surv.radio_clips_played;
        surv_custom_track( clips[index], 1 );
        duration = durations[index];
        if ( index == 3 )
            duration -= 3;
        surv_radio_audio_wait( duration );
        if ( level.surv.game_over )
            break;
        level.surv.radio_clips_played++;
    }

    if ( !level.surv.game_over && level.surv.radio_clips_played == 4 )
    {
        // Start three seconds earlier without truncating the last recording: let its
        // non-looping tail finish naturally under the song. True endings stop both.
        surv_custom_track( level.surv.radio_music, 1, 1 );
        foreach ( player in level.players )
        {
            if ( !isdefined( player ) || !isplayer( player ) || player is_bot() )
                continue;
            player.surv_radio_reward = 1;
            player thread surv_radio_reward();
        }
        surv_radio_audio_wait( 210.931 );
    }
    // No endon("death"/"game_ended") cleanup trap. Ending music may replace the secret,
    // but a wave transition may not. The worker never stops the replacement finale.
    level.surv.radio_audio_active = 0;
}

surv_radio_audio_wait( seconds )
{
    deadline = gettime() + int( ( seconds + 0.15 ) * 1000 );
    while ( !level.surv.game_over && gettime() < deadline )
        wait 0.05;
}

surv_radio_reward()
{
    self endon( "disconnect" );
    // Reserve for every listener, including a downed player. Do not lose the reward to
    // death, stock takeallweapons() on revive, or a shop/bottle weapon-control lock.
    while ( !level.surv.game_over && ( !isalive( self )
            || ( isdefined( self.surv_down ) && self.surv_down )
            || ( isdefined( self.surv_shopping ) && self.surv_shopping )
            || ( isdefined( self.surv_drinking_perk ) && self.surv_drinking_perk ) ) )
        wait 0.05;
    if ( level.surv.game_over )
        return;

    weapon = "raygun_mark2_mp";
    if ( self hasweapon( weapon ) )
        weapon = "raygun_mark2_upgraded_mp";
    // No takeweapon, no forced switch: both existing guns remain usable. If the player
    // already has both Mark II variants, refill rather than invent a duplicate weapon.
    if ( !self hasweapon( weapon ) )
        self giveweapon( weapon );
    self givemaxammo( weapon );
    self surv_remember_radio_loadout();
}

surv_remember_radio_loadout()
{
    if ( !isdefined( self.surv_radio_reward ) || !self.surv_radio_reward )
        return;
    weapons = self getweaponslistprimaries();
    if ( !isdefined( weapons ) || weapons.size == 0 )
        return;
    saved = [];
    foreach ( weapon in weapons )
    {
        if ( weapon == "zombie_perk_bottle_revive_mp" || surv_is_melee_weapon( weapon )
             || surv_is_radio_weapon( weapon ) )
            continue;
        saved[saved.size] = weapon;
    }
    if ( saved.size > 0 )
        self.surv_radio_loadout = saved;
}

surv_clear_wave_radio()
{
    if ( isdefined( level.surv.wave_radio ) )
    {
        level.surv.wave_radio surv_clear_radio_glow();
        level.surv.wave_radio delete();
    }
    level.surv.wave_radio = undefined;
}

surv_clear_radio_glow()
{
    if ( isdefined( self.surv_radio_glow ) )
    {
        self.surv_radio_glow unlink();
        self.surv_radio_glow delete();
        self.surv_radio_glow = undefined;
    }
}

// Normal-wave presentation uses the existing bounded label/value pair: WAVE centred over
// a 2x numeric value for three seconds, then both disappear. No running number is ever passed
// to settext().
surv_wave_start_readout()
{
    self endon( "disconnect" );
    level endon( "game_ended" );

    if ( !isdefined( self.surv_hud_cd ) || !isdefined( self.surv_hud_cd_lbl ) )
        return;

    self.surv_wave_intro = 1;
    self.surv_hud_cd_lbl setpoint( "TOP", "TOP", 0, 50 );
    self.surv_hud_cd_lbl.color = ( 1, 0.85, 0.35 );
    self.surv_hud_cd_lbl settext( "WAVE" );
    self.surv_hud_cd_lbl.alpha = 1;
    self.surv_hud_cd setpoint( "TOP", "TOP", 0, 76 );
    self.surv_hud_cd.fontscale = 2.8;
    self.surv_hud_cd setvalue( level.surv.wave );
    self.surv_hud_cd.alpha = 1;
    wait 3;

    self.surv_wave_intro = 0;
    self.surv_hud_cd_lbl.alpha = 0;
    self.surv_hud_cd.alpha = 0;
    self.surv_hud_cd setpoint( "CENTER", "CENTER", 0, -220 );
    self.surv_hud_cd.fontscale = 1.9;
    self.surv_hud_cd.color = ( 1, 0.85, 0.35 );
    self.surv_hud_cd_lbl setpoint( "CENTER", "CENTER", 0, -246 );
    self.surv_hud_cd_lbl.color = ( 0.75, 0.75, 0.75 );
    self.surv_hud_cd_lbl settext( "NEXT WAVE" );
}

// `secs` is optional -- the between-wave callers pass nothing and get the configured
// intermission; the opening buy phase passes its own length. A T6 call site may pass fewer
// args than the declaration (the rest arrive undefined); more is the fatal direction.
surv_intermission( secs )
{
    t = secs;

    if ( !isdefined( t ) )
        t = level.surv.intermission_time;

    // Replicated countdown consumed by the custom scorebottomleft Lua on both platforms.
    // Unlike setgameendtime(), this remains authoritative in our custom intermission flow.
    makedvarserverinfo( "ui_surv_buy_left", t );
    setdvar( "ui_surv_buy_left", t );
    setdvar( "ui_surv_enemies_left", 0 );

    // ---- READY VOTE ------------------------------------------------------------------
    level.surv.vote_done = 0;

    foreach ( p in level.players )
    {
        if ( !isdefined( p ) || !isplayer( p ) || p is_bot() )
            continue;

        p.surv_vote = 0;
        p thread surv_vote_think();
    }

    while ( t > 0 && !level.surv.game_over )
    {
        if ( !level.surv.vote_done && t > 10 && surv_vote_all_ready() )
        {
            level.surv.vote_done = 1;
            t = 10;
            iprintln( "^2Everyone is ready. ^7Next wave in 10" );
        }

        makedvarserverinfo( "ui_surv_buy_left", t );
        setdvar( "ui_surv_buy_left", t );

        // The countdown only appears for the last 15 s -- a full-minute timer on screen is
        // noise. Inside 10 s it ticks with the stock end-of-match countdown sound.
        foreach ( p in level.players )
        {
            if ( !isdefined( p ) || !isplayer( p ) || p is_bot() )
                continue;

            if ( !isdefined( p.surv_hud_cd ) )
                continue;

            if ( t <= 15 )
            {
                p.surv_hud_cd setvalue( t );
                p.surv_hud_cd.alpha = 1;
                p.surv_hud_cd_lbl.alpha = 1;

                if ( t <= 10 )
                    p playlocalsound( level.surv.snd_countdown );
            }
            else
            {
                p.surv_hud_cd.alpha = 0;
                p.surv_hud_cd_lbl.alpha = 0;
            }
        }

        wait 1;
        t--;
    }

    level notify( "surv_vote_end" );
    makedvarserverinfo( "ui_surv_buy_left", 0 );
    setdvar( "ui_surv_buy_left", 0 );
    surv_hide_countdown();
}

// every living human must be ready; dead / spectating players do not block the vote
surv_vote_all_ready()
{
    alive = 0;
    ready = 0;

    foreach ( p in level.players )
    {
        if ( !isdefined( p ) || !isplayer( p ) || p is_bot() || !isalive( p ) )
            continue;

        alive++;

        if ( isdefined( p.surv_vote ) && p.surv_vote )
            ready++;
    }

    return ( alive > 0 && ready == alive );
}

surv_vote_count()
{
    alive = 0;
    ready = 0;

    foreach ( p in level.players )
    {
        if ( !isdefined( p ) || !isplayer( p ) || p is_bot() || !isalive( p ) )
            continue;

        alive++;

        if ( isdefined( p.surv_vote ) && p.surv_vote )
            ready++;
    }

    return ready + "/" + alive;
}

// Hold USE for 1 s AWAY from every station (at a station, USE opens the shop instead).
surv_vote_think()
{
    self endon( "disconnect" );
    level endon( "surv_vote_end" );
    level endon( "game_ended" );

    wait 1;

    if ( level.surv.wave <= 2 )
        self iprintln( "Hold ^3[{+activate}]^7 away from a station to vote to start the next wave" );

    held = 0;

    while ( !self.surv_vote )
    {
        wait 0.05;

        free = isalive( self )
               && !( isdefined( self.surv_shopping ) && self.surv_shopping )
               && !( isdefined( self.surv_near_station ) && self.surv_near_station )
               && !( isdefined( self.surv_near_revive ) && self.surv_near_revive )
               && !( isdefined( self.surv_reviving ) && self.surv_reviving );

        if ( free && self usebuttonpressed() )
            held++;
        else
            held = 0;

        if ( held >= 20 )
        {
            self.surv_vote = 1;
            self playlocalsound( level.surv.snd_perk );
            iprintln( self.name + " ^7is ready ^3(" + surv_vote_count() + ")" );
        }
    }
}

surv_hide_countdown()
{
    foreach ( p in level.players )
    {
        if ( !isdefined( p ) || !isplayer( p ) || !isdefined( p.surv_hud_cd ) )
            continue;

        p.surv_hud_cd.alpha = 0;
        p.surv_hud_cd_lbl.alpha = 0;
    }
}

// design: wave 1-3 ramp, then a steady climb. Bosses are additive on top of this.
surv_wave_quota( wave )
{
    if ( wave == 1 )
        return 8;

    if ( wave == 2 )
        return 12;

    if ( wave == 3 )
        return 16;

    n = 16 + ( wave - 3 ) * 4;

    if ( n > 60 )
        n = 60;

    return n;
}

surv_active_cap()
{
    hardcap = 18;

    if ( islocalgame() )
        hardcap = 10;

    humans = 0;

    foreach ( p in level.players )
    {
        if ( isdefined( p ) && isplayer( p ) && !p is_bot() )
            humans++;
    }

    cap = level.surv.active_cap_desired;

    if ( cap > hardcap - humans )
        cap = hardcap - humans;

    if ( cap < 2 )
        cap = 2;

    return cap;
}

// -------------------------------------------------------------------------------------
// DOGS  --  the primary enemy
// -------------------------------------------------------------------------------------
// Dogs are spawnactor() AI, not fake clients, so they do NOT consume player slots and are
// not capped by sv_maxclients. Every stock MP map ships a `dog_spawner` entity and the
// pathnode "spawn" set that _dogs.gsc::init_spawns() needs (verified against 13 retail map
// zones), so this works map-wide without any map-side authoring.
surv_count_dogs()
{
    n = 0;

    foreach ( d in getentarray( "attack_dog", "targetname" ) )
    {
        if ( isdefined( d ) && isalive( d ) )
            n++;
    }

    return n;
}

// Build our own dog-spawn node list.
//
// ⚠ level.dog_spawns is populated by _dogs.gsc::init_spawns(), which _load.gsc starts on a
// THREAD and which self-cancels on several conditions (no "spawn" script_noteworthy nodes,
// no dog_spawner, or findpath() failing from a node to all 5 nearest mp_tdm_spawn points).
// Depending on it means a silent no-enemies wave whenever any of that goes sideways, which
// is exactly what happened. Take the node list ourselves, with two fallbacks, and say so.
surv_init_dog_spawns()
{
    level.surv.dogspawns = [];

    if ( isdefined( level.dog_spawns ) && level.dog_spawns.size > 0 )
    {
        level.surv.dogspawns = level.dog_spawns;
        return;
    }

    // fallback 1: the same nodes _dogs uses, without the findpath filtering
    nodes = getnodearray( "spawn", "script_noteworthy" );

    if ( isdefined( nodes ) && nodes.size > 0 )
    {
        level.surv.dogspawns = nodes;
        return;
    }

    // fallback 2: player spawn points. Always present, always reachable.
    pts = maps\mp\gametypes\_spawnlogic::getspawnpointarray( "mp_tdm_spawn" );

    if ( isdefined( pts ) && pts.size > 0 )
    {
        level.surv.dogspawns = pts;
        return;
    }

}

// Spawn ONE dog hostile to the players.
//
// ⛔ We deliberately do NOT use _dogs.gsc::dog_manager_spawn_dog(). That helper calls
// dog_set_owner(), which does `setentityowner(owner)` and hands the dog to a player, and
// the only stock way to undo that is clearentityowner() -- whose sole corpus call site
// sits inside a /# dev block #/. A dev-only builtin cannot be resolved by a retail build,
// which would be an invisible load-time script error. Instead we replicate the spawn from
// its exported parts and simply never set an owner, so .aiteam = "axis" stands on its own.
surv_dog_release_plan()
{
    r = spawnstruct();
    r.node = undefined;
    r.left = 0;
    r.batch = 1;
    r.spacing = 750;
    r.gap = 750;

    if ( level.surv.special == "storm" )
    {
        r.batch = 2;
        r.spacing = 600;
        r.gap = 1200;
    }
    else if ( level.surv.special == "volatile" )
        r.gap = 600;
    else
    {
        profile = randomint( 3 );

        if ( isdefined( level.surv.dog_release_profile ) && profile == level.surv.dog_release_profile )
            profile = ( profile + 1 + randomint( 2 ) ) % 3;

        level.surv.dog_release_profile = profile;

        if ( profile == 1 )
        {
            r.batch = 3;
            r.spacing = 300;
            r.gap = 1650;
        }
        else if ( profile == 2 )
        {
            r.batch = 2;
            r.spacing = 450;
            r.gap = 1050;
        }
    }

    return r;
}

// Pick a new entrance for each group, preferring a different part of the map.
// The pool is the stock validated dog-spawn pool, not arbitrary map coordinates.
surv_dog_release_node( previous )
{
    if ( !isdefined( level.surv.dogspawns ) || level.surv.dogspawns.size == 0 )
        return undefined;

    candidates = [];

    if ( isdefined( previous ) )
    {
        foreach ( n in level.surv.dogspawns )
        {
            if ( distancesquared( n.origin, previous.origin ) >= 262144 )
                candidates[candidates.size] = n;
        }
    }

    if ( candidates.size > 0 )
        return random( candidates );

    return random( level.surv.dogspawns );
}

surv_spawn_dog( wave, release_node )
{
    if ( !isdefined( level.surv.dogspawns ) || level.surv.dogspawns.size <= 0 )
    {
        return false;
    }

    spawner = getent( "dog_spawner", "targetname" );

    if ( !isdefined( spawner ) )
    {
        return false;
    }

    node = random( level.surv.dogspawns );

    if ( isdefined( release_node ) )
        node = release_node;

    dog  = spawner spawnactor();

    if ( !isdefined( dog ) )
    {
        return false;
    }

    dog.surv_wave_dog = 1;
    dog.surv_role = "charger";
    dog.surv_stalk_until = 0;
    dog.surv_stalk_started = 0;
    dog.surv_flank_started = 0;
    dog.surv_flank_until = 0;
    dog.surv_attack_next = 0;
    dog.surv_bite_hit = 0;
    dog.surv_pain_next = 0;
    dog.surv_special = level.surv.special;
    dog.surv_telegraph = 0;
    dog.surv_lure_id = 0;
    dog.surv_elite = 0;
    dog forceteleport( node.origin, node.angles );
    dog maps\mp\killstreaks\_dogs::init_dog();
    dog.aiteam = "axis";
    dog.surv_storm = 0;

    if ( level.surv.special == "storm" )
        dog.surv_storm = 1;

    // Ordinary dogs retain stock shepherds, including the enemy-facing model.
    dog maps\mp\killstreaks\_dogs::dog_set_model();

    hp = int( level.surv.dog_base_health * ( 1 + wave * level.surv.dog_health_per ) );
    rate = level.surv.dog_rate_base;

    if ( level.surv.special == "storm" )
        rate = level.surv.dog_rate_storm;
    else if ( level.surv.special == "volatile" )
        rate = 1; // relentless stock pursuit: no goal-radius pauses

    // ---- ELITE: tougher and faster, aura distinguishes it ----------------------------
    chance = level.surv.elite_chance_base + wave;

    if ( chance > level.surv.elite_chance_cap )
        chance = level.surv.elite_chance_cap;

    if ( randomint( 100 ) < chance )
    {
        dog.surv_elite = 1;
        hp = int( hp * level.surv.elite_hp_mult );
        rate = level.surv.dog_rate_elite;
        dog thread surv_elite_aura();
    }

    if ( level.surv.special == "volatile" )
        rate = 1;

    if ( level.surv.special == "" && !dog.surv_elite )
    {
        roll = randomint( 100 );

        if ( roll < level.surv.dog_flanker_pct )
            dog.surv_role = "flanker";
        else if ( roll < level.surv.dog_flanker_pct + level.surv.dog_stalker_pct )
        {
            dog.surv_role = "stalker";
        }
    }

    if ( level.surv.special != "volatile" && !dog.surv_elite
         && randomint( 100 ) < level.surv.dog_telegraph_pct )
        dog.surv_telegraph = 1;

    // Only special-round dogs wear the wolf model; normal-round elites stay shepherds. Both
    // assignments matter: humans are allied and see the actor's enemy-facing model.
    if ( level.surv.special == "volatile" || level.surv.special == "storm" )
    {
        dog setmodel( "zombie_wolf" );
        dog setenemymodel( "zombie_wolf" );
    }

    dog.maxhealth = hp;
    dog.health    = hp;

    dog thread surv_dog_hunt();
    dog thread surv_dog_rate( rate );
    dog thread surv_dog_hp_guard( hp );

    if ( level.surv.special == "volatile" || level.surv.special == "storm" )
        dog thread surv_dog_visuals();      // isolated from the spawning/AI threads

    return true;
}

// ⛔ setentityanimrate() DOES NOTHING IN MP -- confirmed in game, and the corpus check said
// as much (ZM-only). There is no server-side speed control for an actor on this engine.
//
// What does work: goalradius. A dog whose goal radius is huge believes it has already arrived
// and stops advancing, so cycling the radius makes it advance in bursts. rate is the fraction
// of each second it is allowed to close the distance: 1.0 = stock, 0.25 = a crawl.
surv_dog_rate( rate )
{
    // One radius owner only, including the final-dog acceleration.
    self notify( "surv_dog_rate_changed" );
    self endon( "surv_dog_rate_changed" );
    self endon( "death" );
    self endon( "surv_game_over_retarget" );
    level endon( "game_ended" );

    if ( rate >= 0.95 )
    {
        self.goalradius = 128;
        return;
    }

    normal = 128;

    if ( isdefined( self.surv_hunter ) && self.surv_hunter )
        normal = 32;

    cycle = 1.0;
    moving = cycle * rate;

    for ( ;; )
    {
        // A side-path approach and monkey-bolt lure own their own radius.
        if ( ( isdefined( self.surv_lure_id ) && self.surv_lure_id > 0 )
             || ( isdefined( self.surv_flank_until ) && gettime() < self.surv_flank_until ) )
        {
            wait 0.1;
            continue;
        }

        self.goalradius = normal;
        wait moving;

        if ( ( isdefined( self.surv_lure_id ) && self.surv_lure_id > 0 )
             || ( isdefined( self.surv_flank_until ) && gettime() < self.surv_flank_until ) )
            continue;

        self.goalradius = 4096;      // "already there" -> it holds position
        wait ( cycle - moving );
    }
}

// ⛔ STOCK BUG: _dogs::init_dog() threads dog_health_regen(), whose think loop ends with a
// hard-coded `self.health = 100` about 2 s after ANY damage. Our dogs scale into the
// hundreds, so every dog was being cut to 100 the moment it was first hit. Restore it.
surv_dog_hp_guard( hp )
{
    self endon( "death" );

    if ( hp <= 100 )
        return;

    last = hp;

    for ( ;; )
    {
        wait 0.2;

        if ( self.health == 100 && last > 100 )
            self.health = last;          // the stock regen just stamped 100 over it
        else
            last = self.health;
    }
}

// elites crackle so they read as different at a glance
surv_elite_aura()
{
    self endon( "death" );

    for ( ;; )
    {
        wait 1.4;
        playfx( level.surv.fx_spark, self.origin + ( 0, 0, 20 ) );
    }
}

// The last dog of a wave gets faster and presses right up to its target, so a wave never
// ends with a slow chase around the map.
surv_last_dog_hunter()
{
    level endon( "surv_wave_end" );
    level endon( "game_ended" );

    for ( ;; )
    {
        wait 1;

        if ( level.surv.wave_spawned < level.surv.wave_quota )
            continue;

        dogs = getentarray( "attack_dog", "targetname" );
        alive = [];

        foreach ( d in dogs )
        {
            if ( isdefined( d ) && isalive( d ) )
                alive[alive.size] = d;
        }

        if ( alive.size != 1 )
            continue;

        d = alive[0];

        if ( isdefined( d.surv_hunter ) )
            continue;

        d.surv_hunter = 1;
        d.surv_role = "charger";
        d.surv_stalk_started = 1;
        d.surv_stalk_until = 0;
        d.surv_telegraph = 0;
        d.goalradius = 32;
        d thread surv_dog_rate( level.surv.dog_rate_last );
        d thread surv_elite_aura();
        surv_play_2d( level.surv.snd_thunder_far );
    }
}

// Our own hunt loop, replacing _dogs.gsc::dog_patrol().
//
// dog_patrol() is written for the KILLSTREAK: it drifts toward map objectives, and it will
// only home in on a player who fired within the last 3 seconds
// (`if ( gettime() - player.lastfiretime > 3000 ) continue;` in dog_patrol_near_enemy).
// Otherwise it falls back to `self.script_owner` -- which survival dogs deliberately do not
// have -- and then to wandering within 1024 units of wherever it already is. For a killstreak
// that reads as menacing patrolling; for a survival wave it reads as "the dogs never came".
//
// This version always paths at the nearest living human, firing or not.
//
// ⚠ setgoalentity() and setgoalpos() do NOT exist on this build -- only setgoalnode() -- so
// the goal has to be a pathnode near the target, refreshed as the target moves.
surv_dog_hunt()
{
    self endon( "death" );
    self endon( "surv_game_over_retarget" );
    self endon( "surv_pap_lure" );
    level endon( "game_ended" );

    for ( ;; )
    {
        if ( isdefined( self.surv_wave_dog ) && self.surv_wave_dog
             && self.surv_role == "stalker" && !self.surv_stalk_started )
        {
            target = surv_nearest_human( self.origin );

            if ( isdefined( target ) && distance( self.origin, target.origin ) <= level.surv.dog_approach_dist )
            {
                self.surv_stalk_started = 1;
                self.surv_stalk_until = gettime() + level.surv.dog_stalk_ms;
            }
        }

        if ( isdefined( self.surv_wave_dog ) && self.surv_wave_dog
             && self.surv_role == "flanker" && !self.surv_flank_started )
        {
            target = surv_nearest_human( self.origin );
            side = undefined;

            if ( isdefined( target ) && distance( self.origin, target.origin ) <= level.surv.dog_approach_dist )
            {
                self.surv_flank_started = 1;

                if ( distance( self.origin, target.origin ) > 300 )
                    side = self surv_dog_side_node( target );
            }

            if ( isdefined( side ) )
            {
                self.surv_flank_until = gettime() + level.surv.dog_flank_ms;
                self clearentitytarget();
                self.ignoreall = 1;
                self.goalradius = 40;
                self setgoalnode( side );

                while ( gettime() < self.surv_flank_until
                        && self.surv_role == "flanker"
                        && distance( self.origin, side.origin ) > 80 )
                    wait 0.15;

                // This loop ends on a lure notify. In that case the lure owns ignoreall
                // and resets it itself; do not add a competing cleanup watcher.
                self.surv_flank_until = 0;
                self.ignoreall = 0;
                self.goalradius = 128;
            }
        }

        // Once the AI has a LIVE playable enemy, the engine's combat behaviour owns the dog.
        // Clear stale targets left behind by death/self-revive; otherwise the actor can keep a
        // valid entity handle whose combat state was destroyed with the old life.
        if ( isdefined( self.enemy ) )
        {
            enemy_ok = 0;

            if ( isplayer( self.enemy ) && isalive( self.enemy )
                 && ( !isdefined( self.enemy.sessionstate ) || self.enemy.sessionstate == "playing" )
                 && !( isdefined( self.enemy.surv_down ) && self.enemy.surv_down ) )
                enemy_ok = 1;

            if ( enemy_ok )
            {
                // Poll pending roles promptly so their approach starts while it is visible.
                if ( ( self.surv_role == "stalker" && !self.surv_stalk_started )
                     || ( self.surv_role == "flanker" && !self.surv_flank_started ) )
                    wait 0.35;
                else
                    wait 2;
                continue;
            }

            // Stock _dogs::dog_leave() uses this exact actor command to release its target.
            self clearentitytarget();
        }

        target = surv_nearest_human( self.origin );

        if ( !isdefined( target ) )
        {
            wait 1;
            continue;
        }

        node  = undefined;
        nodes = getnodesinradius( target.origin, 768, 0, 160, "Path", 8 );

        if ( isdefined( nodes ) && nodes.size > 0 )
            node = nodes[ randomint( nodes.size ) ];
        else
            node = getnearestnode( target.origin );

        if ( isdefined( node ) )
            self setgoalnode( node );

        if ( ( self.surv_role == "stalker" && !self.surv_stalk_started )
             || ( self.surv_role == "flanker" && !self.surv_flank_started ) )
            wait 0.35;
        else
            wait 2.5;   // re-path on a timer; the target is moving
    }
}

surv_dog_side_node( target )
{
    toward = target.origin - self.origin;
    span = distance( ( 0, 0, 0 ), ( toward[0], toward[1], 0 ) );

    if ( span < 1 )
        return undefined;

    side = 1;

    if ( randomint( 2 ) == 0 )
        side = -1;

    // Search around the side approach itself. The old eight nodes around the player were
    // generally all too close to the direct chase line to qualify as a flank.
    anchor = target.origin + ( toward[1] * 360 * side / span, -toward[0] * 360 * side / span, 0 );
    nodes = getnodesinradius( anchor, 300, 0, 160, "Path", 8 );

    if ( !isdefined( nodes ) || nodes.size == 0 )
        return undefined;

    best = undefined;
    bestscore = 0;

    foreach ( n in nodes )
    {
        offset = n.origin - target.origin;
        lateral = abs( offset[0] * toward[1] - offset[1] * toward[0] ) / span;

        if ( lateral < 160 || distance( n.origin, target.origin ) < 180
             || distance( self.origin, n.origin ) > span + 450 )
            continue;

        if ( !findpath( self.origin, n.origin, self, 1, 0 )
             || !findpath( n.origin, target.origin, self, 1, 0 ) )
            continue;

        score = distance( n.origin, anchor ) + distance( self.origin, n.origin ) * 0.25;

        if ( !isdefined( best ) || score < bestscore )
        {
            best = n;
            bestscore = score;
        }
    }

    return best;
}

// Stock dog_move::shouldrun fallback, with a short, bounded stalker approach.
// No per-frame path search here: this is called by the stock 0.2 s movement loop.
surv_dog_should_run()
{
    if ( isdefined( self.surv_wave_dog ) && self.surv_wave_dog
         && self.surv_role == "stalker" && self.surv_lure_id == 0
         && gettime() < self.surv_stalk_until )
    {
        if ( !isdefined( self.enemy ) || distance( self.origin, self.enemy.origin ) > 220 )
            return false;

        self.surv_stalk_until = 0;
    }

    if ( isdefined( self.enemy ) )
        return true;

    if ( self.lookaheaddist <= 90 )
        return false;

    angles = vectortoangles( self.lookaheaddir );
    yaw_desired = absangleclamp180( angles[1] );
    yaw = absangleclamp180( self.angles[1] );
    return abs( yaw_desired - yaw ) < 8;
}

// Preserve the stock attack animation, its duration and its dog_melee notetrack.
// Never call the replaced function as a fallback: that would recurse through the hook.
surv_dog_bite( player )
{
    self endon( "killanimscript" );
    self set_orient_mode( "face enemy" );
    self animmode( "gravity", 0 );
    self.safetochangescript = 0;
    telegraph = 0;
    before_hit = 0;

    if ( isdefined( self.surv_wave_dog ) && self.surv_wave_dog )
    {
        before_hit = self.surv_bite_hit;
        telegraph = self.surv_telegraph && gettime() >= self.surv_attack_next
                    && self.surv_lure_id == 0 && level.surv.phase == "combat"
                    && !level.surv.game_over;

        if ( telegraph )
        {
            // Reserve before waiting. Fixed cooldown rather than one pause per bite.
            self.surv_attack_next = gettime() + level.surv.dog_attack_cd_ms;
            self playsound( "aml_dog_growl" );
            self setanimstate( "combat_attackidle_growl" );
            self maps\mp\animscripts\shared::donotetracksfortime( level.surv.dog_telegraph_sec, "done" );
        }

        if ( !isdefined( player ) || !isalive( player ) || self.surv_lure_id > 0
             || ( isdefined( player.surv_down ) && player.surv_down )
             || level.surv.game_over || level.surv.phase != "combat" )
        {
            self.safetochangescript = 1;
            self animmode( "none", 0 );
            return;
        }
    }

    attack_time = 1.2 + randomfloat( 0.4 );
    self setanimstate( "combat_attack_run" );
    self maps\mp\animscripts\shared::donotetracksfortime( attack_time, "done",
           maps\mp\animscripts\dog_combat::handlemeleebiteattacknotetracks, player );

    if ( telegraph && self.surv_bite_hit == before_hit && self.surv_lure_id == 0
         && level.surv.phase == "combat" && !level.surv.game_over )
    {
        self setanimstate( "combat_attackidle" );
        self maps\mp\animscripts\shared::donotetracksfortime( level.surv.dog_recovery_sec, "done" );
    }

    self.safetochangescript = 1;
    self animmode( "none", 0 );
}

// Native damage enters this stock animation script; never thread pain alongside
// movement/combat ourselves. Chance is sampled once per cooldown, not once per bullet.
surv_dog_pain()
{
    self endon( "killanimscript" );
    self setaimanimweights( 0, 0 );

    if ( isdefined( self.enemy ) && isdefined( self.enemy.syncedmeleetarget )
         && self.enemy.syncedmeleetarget == self )
    {
        self unlink();
        self.enemy.syncedmeleetarget = undefined;
    }

    if ( isdefined( self.surv_wave_dog ) && self.surv_wave_dog )
    {
        if ( self.surv_special != "" || self.surv_elite || self.surv_lure_id > 0
             || gettime() < self.surv_pain_next || level.surv.phase != "combat"
             || level.surv.game_over )
            return;

        self.surv_pain_next = gettime() + level.surv.dog_pain_cd_ms;

        if ( randomint( 100 ) >= level.surv.dog_pain_pct )
            return;
    }

    speed = length( self getvelocity() );
    direction = maps\mp\animscripts\utility::getanimdirection( self.damageyaw );

    if ( speed > level.dogrunpainspeed )
        pain_anim = "pain_run_" + direction;
    else
        pain_anim = "pain_" + direction;

    self setanimstate( pain_anim );
    self maps\mp\animscripts\shared::donotetracksfortime( 0.2, "done" );
}

surv_nearest_human( origin )
{
    best  = undefined;
    bestd = 0;

    foreach ( p in level.players )
    {
        if ( !isdefined( p ) || !isplayer( p ) || p is_bot() )
            continue;

        if ( !isalive( p ) )
            continue;

        if ( isdefined( p.sessionstate ) && p.sessionstate != "playing" )
            continue;

        d = distancesquared( origin, p.origin );

        if ( !isdefined( best ) || d < bestd )
        {
            best  = p;
            bestd = d;
        }
    }

    return best;
}

// On-screen diagnostics. iprintln is confirmed working on this build; this is the only way
// to see anything at all, since retail compiles the script-error detail out.
// Dogs are ACTORS: level.onplayerkilled never fires for them. The engine path is
// CodeCallback_ActorKilled -> level.callbackactorkilled (8 args).
surv_onactorkilled( einflictor, eattacker, idamage, smeansofdeath, sweapon, vdir, shitloc, timeoffset )
{
    popup_reward = undefined;
    // Count real dog deaths, not the quota credits used to finish a Hardpoint or deleted dogs.
    if ( isdefined( level.surv ) && !level.surv.game_over
         && level.surv.phase == "combat" && isdefined( self.targetname )
         && self.targetname == "attack_dog" && !isdefined( self.surv_result_counted ) )
    {
        self.surv_result_counted = 1;
        level.surv.total_dogs_killed++;
    }

    if ( isdefined( level.surv ) && level.surv.special == "volatile" && level.surv.phase == "combat" )
        level thread surv_dog_blast( self.origin );

    if ( isdefined( level.surv ) && level.surv.phase == "combat" )
    {
        level.surv.wave_kills++;
        surv_powerup_roll( self.origin );
    }

    if ( isdefined( eattacker ) && isplayer( eattacker ) && !eattacker is_bot() )
    {
        // Actor deaths bypass the player-kill path, so explicitly advance the match kill stat
        // that the scoreboard's Kills column reads. Money remains a separate current balance.
        eattacker maps\mp\gametypes\_globallogic_score::incpersstat( "kills", 1 );
        eattacker.kills = eattacker.pers["kills"];

        reward = level.surv.reward_dog;

        if ( isdefined( smeansofdeath ) && issubstr( smeansofdeath, "MELEE" ) )
            reward += level.surv.reward_melee;

        if ( isdefined( self.surv_elite ) && self.surv_elite )
            reward += level.surv.reward_elite;

        // ---- COMBO: kills inside the window stack a bonus -----------------------------
        if ( !isdefined( eattacker.surv_combo ) || !isdefined( eattacker.surv_last_kill )
             || gettime() - eattacker.surv_last_kill > level.surv.combo_window )
            eattacker.surv_combo = 0;

        eattacker.surv_combo++;
        eattacker.surv_last_kill = gettime();

        if ( eattacker.surv_combo > level.surv.combo_cap )
            eattacker.surv_combo = level.surv.combo_cap;

        if ( eattacker.surv_combo > 1 )
        {
            reward += level.surv.combo_step * eattacker.surv_combo;

            if ( eattacker.surv_combo == 5 || eattacker.surv_combo == level.surv.combo_cap )
                eattacker iprintlnbold( "^3x" + eattacker.surv_combo + " STREAK" );
        }

        if ( level.surv.double_points_left > 0 )
            reward *= 2;

        eattacker surv_give_money( reward );
        popup_reward = reward;
    }

    custom_popup = isdefined( popup_reward );
    momentum_was_disabled = 0;

    if ( isdefined( level.disablemomentum ) )
        momentum_was_disabled = level.disablemomentum;

    // Stock always emits +50, which does not represent Survival's melee, combo, elite or
    // Double Points rewards. Suppress only that original LUI event for direct player kills;
    // all stock dog stats, challenges and scoring still execute normally.
    if ( custom_popup )
        level.disablemomentum = 1;

    maps\mp\gametypes\_globallogic_actor::callback_actorkilled( einflictor, eattacker, idamage,
                                                                smeansofdeath, sweapon, vdir,
                                                                shitloc, timeoffset );

    if ( custom_popup )
    {
        level.disablemomentum = momentum_was_disabled;
        popup_label = maps\mp\gametypes\_rank::getscoreinfolabel( "killed_dog" );
        popup_rampage = maps\mp\gametypes\_rank::doesscoreinfocounttowardrampage( "killed_dog" );
        eattacker maps\mp\gametypes\_globallogic_score::giveplayermomentumnotification(
            popup_reward, popup_label, undefined, popup_rampage );
    }

    // The stock actor callback processes its own killed_dog score event. Reassert the Survival
    // meaning of Score afterwards so that column can never drift away from current money.
    if ( isdefined( eattacker ) && isplayer( eattacker ) && !eattacker is_bot() )
        eattacker surv_sync_scoreboard();
}

// -------------------------------------------------------------------------------------
// DOG POWERUPS -- MP-safe models with stock Zombies cadence and Kill Confirmed motion
// -------------------------------------------------------------------------------------
surv_powerup_roll( origin )
{
    if ( level.surv.powerup_drops >= level.surv.powerup_drop_max )
        return;

    level.surv.powerup_score += level.surv.powerup_score_per_dog;
    score_drop = ( level.surv.powerup_score >= level.surv.powerup_next );
    random_drop = ( randomint( 1000 ) < level.surv.powerup_random_chance );

    if ( !score_drop && !random_drop )
        return;

    if ( score_drop )
    {
        level.surv.powerup_next = level.surv.powerup_score + level.surv.powerup_increment;
        level.surv.powerup_increment = int( level.surv.powerup_increment * 1.14 );
    }

    kind = "max_ammo";

    if ( level.surv.powerup_last == "max_ammo" )
        kind = "double_points";
    else if ( level.surv.powerup_last == "" && randomint( 2 ) )
        kind = "double_points";

    level.surv.powerup_last = kind;
    level.surv.powerup_drops++;
    surv_spawn_powerup( origin, kind );
}

surv_spawn_powerup( origin, kind )
{
    // Stock _zm_powerups::powerup_drop hovers the model 40 units above the drop point.
    base = surv_ground( origin ) + ( 0, 0, 40 );
    item = spawn( "script_model", base );

    if ( kind == "max_ammo" )
        item setmodel( "zombie_ammocan" );
    else
        item setmodel( "zombie_x2_icon" );

    item.angles = ( 0, randomint( 360 ), 0 );
    item notsolid();
    item.surv_powerup_kind = kind;
    item.surv_powerup_claimed = 0;
    // Stock CSC plays this once on tag_origin. A tracked carrier provides the same effect
    // without registering Zombies clientfields in MP or leaking repeated looping FX.
    item.surv_powerup_glow = surv_attach_fx( item, level.surv.fx_powerup_on, 0 );
    playsoundatposition( level.surv.snd_power_drop, base );

    item thread surv_powerup_visual();
    item thread surv_powerup_touch();
    item thread surv_powerup_timeout();
    item thread surv_powerup_game_end_cleanup();
}

surv_powerup_visual()
{
    self endon( "death" );

    for ( ;; )
    {
        // Stock _zm_powerups::powerup_wobble: eased, gently tumbling rotations rather
        // than a rigid yaw spinner. The model stays suspended at its grounded spawn height.
        waittime = randomfloatrange( 2.5, 5 );
        yaw = randomint( 360 );
        if ( yaw > 300 )
            yaw = 300;
        else if ( yaw < 60 )
            yaw = 60;
        new_angles = ( -60 + randomint( 120 ), self.angles[1] + yaw, -45 + randomint( 90 ) );
        self rotateto( new_angles, waittime, waittime * 0.5, waittime * 0.5 );
        wait( randomfloat( waittime - 0.1 ) );
    }
}

surv_powerup_touch()
{
    self endon( "death" );

    for ( ;; )
    {
        if ( level.surv.game_over )
        {
            self surv_powerup_delete();
            return;
        }
        // Match stock powerup_grab's squared 64-unit range without a separate trigger.
        foreach ( player in level.players )
        {
            if ( !isdefined( player ) || !isplayer( player ) || player is_bot() || !isalive( player ) )
                continue;
            if ( isdefined( player.surv_down ) && player.surv_down )
                continue;
            if ( distancesquared( player.origin, self.origin ) >= 4096 )
                continue;
            if ( self.surv_powerup_claimed )
                return;
            self.surv_powerup_claimed = 1;
            playfx( level.surv.fx_powerup_grab, self.origin );
            playfx( level.surv.fx_powerup_wave, self.origin );
            surv_powerup_apply( self.surv_powerup_kind );
            self surv_powerup_delete();
            return;
        }
        wait 0.05;
    }
}

surv_powerup_apply( kind )
{
    if ( kind == "max_ammo" )
    {
        foreach ( p in level.players )
        {
            if ( !isdefined( p ) || !isplayer( p ) || p is_bot() || !isalive( p ) )
                continue;

            foreach ( weapon in p getweaponslistprimaries() )
                p givemaxammo( weapon );

            foreach ( weapon in p getweaponslist() )
            {
                if ( weapon == "satchel_charge_mp" || weapon == "sticky_grenade_mp" )
                    p setweaponammoclip( weapon, level.surv.grenade_stack_max );
            }

            // Max Ammo changes every living player's inventory, so every beneficiary hears
            // the stock pickup locally even though only one person touched the world item.
            p playlocalsound( level.surv.snd_power_pickup );
            p iprintlnbold( "^2MAX AMMO" );
        }

        // Zombies' announcer is local/non-positional for every listener, including downed
        // squadmates. Call once outside the inventory loop, not from the dropped model.
        surv_play_2d( level.surv.snd_max_ammo_voice );
        return;
    }

    if ( kind == "double_points" )
    {
        // A second pickup restarts the shared 30-second window; it never adds its duration
        // to the time remaining. Natural drops retain the bounded Zombies-style cadence.
        level.surv.double_points_left = 1;
        level.surv.double_points_serial++;

        foreach ( p in level.players )
        {
            if ( !isdefined( p ) || !isplayer( p ) || p is_bot() )
                continue;

            // Double Points is shared too; mirror the same all-beneficiaries routing.
            p playlocalsound( level.surv.snd_power_pickup );
            p iprintlnbold( "^3DOUBLE POINTS" );
            p surv_double_points_hud( 1 );
        }

        surv_play_2d( level.surv.snd_double_points_voice );
        level thread surv_double_points_clock( level.surv.double_points_serial );

        return;
    }

}

surv_double_points_clock( serial )
{
    level endon( "game_ended" );
    level endon( "surv_end_presentation" );

    // A new pickup changes the serial, ending this clock and starting a fresh 30 seconds.
    // The clock never pauses for a buy phase.
    for ( i = 0; i < 150; i++ )
    {
        wait 0.2;

        if ( serial != level.surv.double_points_serial )
            return;

        visible = 1;

        if ( i >= 100 )
            visible = i % 2;

        foreach ( p in level.players )
        {
            if ( isdefined( p ) && isplayer( p ) && !p is_bot() )
                p surv_double_points_hud( visible );
        }
    }

    level.surv.double_points_left = 0;

    foreach ( p in level.players )
    {
        if ( isdefined( p ) && isplayer( p ) && !p is_bot() )
        {
            if ( isdefined( p.surv_hud_double_points ) )
            {
                p.surv_hud_double_points destroy();
                p.surv_hud_double_points = undefined;
            }

        }
    }
}

// Zombies drives a clientfield with states 1/2/3 for steady and increasingly rapid flashing.
// MP has no matching Zombies clientfield registration, so reproduce that presentation with the
// mode's dedicated Double Points material: steady until ten seconds, then accelerating alpha
// flashes. It is created only while active and costs exactly one temporary HUD element.
surv_double_points_hud( visible )
{
    if ( !isdefined( self.surv_hud_double_points ) )
    {
        self.surv_hud_double_points = self createicon( "double_points_hud_ub", 35, 35 );
        self.surv_hud_double_points setpoint( "TOPRIGHT", "TOPRIGHT", -2, -18 );
        self.surv_hud_double_points.sort = 4;
        self.surv_hud_double_points.hidewheninmenu = 1;
    }

    self.surv_hud_double_points.alpha = visible;
}

surv_powerup_timeout()
{
    self endon( "death" );

    // Stock lifetime remains 26.5 seconds, but its final warning accelerates in stages.
    wait 15;
    for ( i = 0; i < 40; i++ )
    {
        if ( i % 2 )
            self hide();
        else
            self show();
        if ( i < 15 )
            wait 0.5;
        else if ( i < 25 )
            wait 0.25;
        else
            wait 0.1;
    }
    self surv_powerup_delete();
}

surv_powerup_game_end_cleanup()
{
    // Do not endon game_ended: the cleanup must actually execute when that event arrives.
    self endon( "death" );
    level waittill( "game_ended" );
    self surv_powerup_delete();
}

surv_powerup_delete()
{
    if ( isdefined( self.surv_powerup_glow ) )
    {
        self.surv_powerup_glow unlink();
        self.surv_powerup_glow delete();
        self.surv_powerup_glow = undefined;
    }
    self delete();
}

// -------------------------------------------------------------------------------------
// KILL HOOK
// -------------------------------------------------------------------------------------
surv_onplayerkilled( einflictor, attacker, idamage, smeansofdeath, sweapon, vdir, shitloc, psoffsettime, deathanimduration )
{
    // 'self' is the victim.
    if ( self is_bot() )
        return;

    self surv_remember_radio_loadout();
    hadquickrevive = self surv_has_perk_label( "QUICK REVIVE" );
    hadquickrevivepro = self surv_has_pro_perk( "QUICK REVIVE" );

    // ---- a human went down: going down removes ALL PERKS -----------------------------
    self.surv_perks = [];
    self.surv_pro_perks = [];
    self.surv_pro_menu_unlocked = 0;
    self clearperks();
    self.maxhealth = level.surv.player_health;
    self.surv_armor  = 0;
    self.surv_plates = 0;
    self surv_update_hud();

    // Downed players now STAY down (surv_mayspawn) until the next wave starts or a squadmate
    // buys them back at SUPPLIES. That is also what makes "everyone is down" a stable state,
    // so the game can end the moment it happens instead of on a lucky poll.
    self.surv_down = 1;

    // Solo Quick Revive is a consumable self-revive. It was removed above before this
    // thread starts, so the RADIO row becomes available again after the player returns.
    if ( surv_solo() && hadquickrevive )
    {
        self thread surv_quick_self_revive( hadquickrevivepro );
        return;
    }

    // ---- SOLO MERCY: one free pick-up per match from the configured wave on ----------
    if ( surv_solo() && !isdefined( level.surv.mercy_used ) && level.surv.wave >= level.surv.mercy_wave )
    {
        level.surv.mercy_used = 1;
        self thread surv_mercy_revive();
        return;
    }

    self iprintln( "^3You return next wave, or a squadmate can revive you at your terminal" );
    self thread surv_drop_revive_terminal();
    level thread surv_check_all_down();
}

surv_has_perk_label( label )
{
    if ( !isdefined( self.surv_perks ) )
        return false;

    foreach ( owned in self.surv_perks )
    {
        if ( owned == label )
            return true;
    }

    return false;
}

surv_has_pro_perk( label )
{
    if ( !isdefined( self.surv_pro_perks ) )
        return false;

    foreach ( owned in self.surv_pro_perks )
    {
        if ( owned == label )
            return true;
    }

    return false;
}

surv_has_all_base_perks()
{
    foreach ( perk in level.surv.perks )
    {
        if ( !self surv_has_perk_label( perk.label ) )
            return false;
    }

    return true;
}

surv_grant_perk( label )
{
    if ( self surv_has_perk_label( label ) )
        return false;

    if ( !isdefined( self.surv_perks ) )
        self.surv_perks = [];

    oldmax = self.maxhealth;
    self.surv_perks[ self.surv_perks.size ] = label;
    self surv_apply_perks();

    if ( label == "JUGGERNOG" && self.maxhealth > oldmax )
    {
        self.health += self.maxhealth - oldmax;

        if ( self.health > self.maxhealth )
            self.health = self.maxhealth;
    }

    self iprintlnbold( "^3PERK ACQUIRED: ^7" + label );
    self surv_update_hud();
    return true;
}

surv_grant_pro_perk( label )
{
    if ( !self surv_has_perk_label( label ) || self surv_has_pro_perk( label ) )
        return false;

    if ( !isdefined( self.surv_pro_perks ) )
        self.surv_pro_perks = [];

    oldmax = self.maxhealth;
    self.surv_pro_perks[self.surv_pro_perks.size] = label;
    self surv_apply_perks();

    if ( label == "JUGGERNOG" && self.maxhealth > oldmax )
    {
        self.health += self.maxhealth - oldmax;

        if ( self.health > self.maxhealth )
            self.health = self.maxhealth;
    }

    self iprintlnbold( "^7PRO PERK ACQUIRED: " + label + "+" );
    self surv_update_hud();
    return true;
}

// Re-apply the whole owned set. Cheaper and more robust than tracking individual
// specialties, and it survives the respawn path clearing perks.
surv_apply_perks()
{
    if ( !isdefined( self.surv_perks ) )
        return;

    self.maxhealth = level.surv.player_health;

    if ( self surv_has_perk_label( "JUGGERNOG" ) )
        self.maxhealth += level.surv.juggernog_health_bonus;

    if ( self surv_has_pro_perk( "JUGGERNOG" ) )
        self.maxhealth += level.surv.juggernog_pro_bonus;

    if ( self.health > self.maxhealth )
        self.health = self.maxhealth;

    foreach ( label in self.surv_perks )
    {
        for ( i = 0; i < level.surv.perks.size; i++ )
        {
            if ( level.surv.perks[i].label != label )
                continue;

            foreach ( spec in level.surv.perks[i].list )
                self setperk( spec );
        }
    }

    if ( self surv_has_pro_perk( "SPEED COLA" ) )
        self setperk( "specialty_fastreload" );

    if ( isalive( self ) && !( isdefined( self.surv_shopping ) && self.surv_shopping ) )
        self setmovespeedscale( self surv_player_move_scale() );
}

surv_player_move_scale()
{
    if ( self surv_has_pro_perk( "STAMIN-UP" ) )
        return level.surv.staminup_pro_speed;

    return 1;
}

// MP has one universal fire-rate perk. Double Tap+ keeps that base increase and layers the
// retail Rapid Fire attachment onto weapon families that actually ship it. The fitted ref is
// owned by this player only, while surv_pap_key() keeps their personal Pack-a-Punch tier/camo.
surv_doubletap_pro_watch()
{
    self endon( "disconnect" );

    for ( ;; )
    {
        wait 0.2;

        if ( !self surv_has_pro_perk( "DOUBLE TAP" ) || !isalive( self )
             || ( isdefined( self.surv_shopping ) && self.surv_shopping ) )
            continue;

        weapon = self getcurrentweapon();
        base = strtok( weapon, "+" )[0];
        cat = surv_weapon_category( base );

        if ( ( cat != "smg" && cat != "lmg" ) || issubstr( weapon, "+rf" ) )
            continue;

        fitted = weapon + "+rf";
        stock = self getweaponammostock( weapon );
        clip = self getweaponammoclip( weapon );
        key = surv_pap_key( weapon );
        self takeweapon( weapon );

        if ( isdefined( self.surv_pap_tier ) && isdefined( self.surv_pap_tier[key] ) )
            self giveweapon( fitted, 0, level.surv.pap_camos[self.surv_pap_tier[key] - 1] );
        else
            self giveweapon( fitted );

        self setspawnweapon( fitted );
        self setweaponammostock( fitted, stock );
        self setweaponammoclip( fitted, clip );
        self switchtoweapon( fitted );
        self.surv_weapon = fitted;
        self surv_remember_radio_loadout();
        self surv_update_pap_hud( fitted );
    }
}

surv_c4_secret_watch()
{
    self endon( "disconnect" );

    for ( ;; )
    {
        self waittill( "grenade_fire", charge, weapon );

        if ( weapon != "satchel_charge_mp" || level.surv.phase != "intermission"
             || ( isdefined( self.surv_pro_menu_unlocked ) && self.surv_pro_menu_unlocked )
             || !self surv_has_all_base_perks() )
            continue;

        self thread surv_c4_secret_track( charge );
    }
}

surv_c4_secret_track( charge )
{
    self endon( "disconnect" );
    level endon( "game_ended" );

    if ( !isdefined( charge ) )
        return;

    last = charge.origin;

    while ( isdefined( charge ) )
    {
        last = charge.origin;
        wait 0.05;
    }

    if ( level.surv.phase != "intermission" || !isalive( self )
         || !self surv_has_all_base_perks() )
        return;

    near_perks = 0;

    foreach ( vendor in level.surv_vendors )
    {
        if ( isdefined( vendor ) && vendor.type == "perks"
             && distance( last, vendor.origin ) <= level.surv.pro_perk_c4_radius )
            near_perks = 1;
    }

    if ( !near_perks )
        return;

    self.surv_pro_menu_unlocked = 1;
    self.surv_pro_perks = [];
    self playlocalsound( level.surv.snd_secret );
    self iprintlnbold( "^7PRO PERKS UNLOCKED" );
}

// -------------------------------------------------------------------------------------
// DAMAGE  --  armor on the way in, boss multiplier on the way out
// -------------------------------------------------------------------------------------
// Must return a value: <=0 fully negates, otherwise it REPLACES idamage.
surv_onplayerdamage( einflictor, eattacker, idamage, idflags, smeansofdeath, sweapon, vpoint, vdir, shitloc, psoffsettime )
{
    // Actual damage, not animation completion, confirms whether a bite connected.
    if ( isdefined( eattacker ) && isai( eattacker )
         && isdefined( eattacker.surv_wave_dog ) && eattacker.surv_wave_dog
         && sweapon == "dog_bite_mp" )
        eattacker.surv_bite_hit++;

    // figureoutattacker() leaves Survival's ownerless dog actor intact. Require both that
    // actor identity and its spawn-time storm flag so ordinary dogs can never shock.
    stormbite = isdefined( eattacker ) && isai( eattacker )
                && isdefined( eattacker.targetname ) && eattacker.targetname == "attack_dog"
                && isdefined( eattacker.surv_storm ) && eattacker.surv_storm
                && sweapon == "dog_bite_mp";

    // armor absorbs a fraction and degrades as it does
    if ( isdefined( self.surv_armor ) && self.surv_armor > 0 && isdefined( self.surv_plates )
         && self.surv_plates > 0 )
    {
        reduction = level.surv.armor_reduction[ self.surv_armor ];
        absorbed  = int( idamage * reduction );
        idamage   = idamage - absorbed;

        // durability drains in proportion to what it soaked
        self.surv_plates -= absorbed;

        if ( self.surv_plates <= 0 )
        {
            self.surv_plates = 0;
            self.surv_armor  = 0;
            self playlocalsound( level.surv.snd_armor_break );
            self iprintlnbold( "^1ARMOR DESTROYED" );
        }

        self surv_update_hud();
    }

    if ( idamage < 1 )
        idamage = 1;

    // The callback runs before damage is applied. Skip lethal bites so a player who is about
    // to enter the downed state never starts a shock effect on the way out.
    if ( stormbite && level.surv.phase == "combat" && isalive( self ) && idamage < self.health
         && !( isdefined( self.surv_down ) && self.surv_down )
         && !( isdefined( self.surv_shopping ) && self.surv_shopping ) )
    {
        now = gettime();

        if ( !isdefined( self.surv_storm_shock_until ) || now >= self.surv_storm_shock_until )
        {
            // Reserve synchronously: multiple bites in one frame cannot start stacked threads.
            self.surv_storm_shock_until = now + 2500;
            self thread surv_storm_bite_shock();
        }
    }

    return idamage;
}

// Stock _proximity_grenade::damageplayerinradius sequence, minus its whole-HUD hide and DOT.
// _load registers the matching tazered clientfield on server and client for every MP mode;
// _weapons precaches both shellshocks and the proximity module precaches this rumble.
surv_storm_bite_shock()
{
    self endon( "disconnect" );
    self endon( "death" );
    self thread surv_storm_shock_death_cleanup();

    playfxontag( level.surv.fx_elec, self, "J_SpineUpper" );

    if ( self mayapplyscreeneffect() )
    {
        self shellshock( "proximity_grenade", 1.5, 0 );
        self setclientfieldtoplayer( "tazered", 1 );
    }

    self playrumbleonentity( "proximity_grenade" );
    self playsound( "wpn_taser_mine_zap" );
    wait 1.5;

    self shellshock( "proximity_grenade_exit", 0.6, 0 );
    self setclientfieldtoplayer( "tazered", 0 );
    self stoprumble( "proximity_grenade" );
    self notify( "surv_storm_shock_done" );
}

// Do not put cleanup after waittill("death") in an endon("death") thread. This separate
// stock-style watcher survives long enough to clear the clientfield and rumble on a lethal hit.
surv_storm_shock_death_cleanup()
{
    self endon( "disconnect" );
    self endon( "surv_storm_shock_done" );
    self waittill( "death" );
    self stoprumble( "proximity_grenade" );
    self setblur( 0, 0 );
    self setclientfieldtoplayer( "tazered", 0 );
}

// -------------------------------------------------------------------------------------
// ATMOSPHERE  --  gradual, never abrupt, never fully black
// -------------------------------------------------------------------------------------
// Everything here is a `setdvar` or `setvolfog`, both of which every map's own createart
// script already calls in retail. The transition is deliberately slow (default 5 s):
// snapping the world dark reads as a bug, ramping it reads as weather rolling in.
// Ramp toward `to_t`: 0 = the map's normal lit state, 1 = full storm.
//
// ⛔ THREE THINGS THAT MADE THE FIRST VERSION DO NOTHING AT ALL:
//  1. `level notify("surv_atmos"); level endon("surv_atmos");` in the same thread. A thread
//     that notifies a token and then registers endon on it can terminate itself on the spot.
//     Replaced with an explicit generation counter, which has no notify semantics at all.
//  2. `f = i / steps` is INTEGER division -- 1/100 is 0, so every intermediate step computed
//     the starting value and only the final iteration moved. Forced to float with `i * 1.0`.
//  3. setvolfog's 17th argument is a transition time, and EVERY retail call site passes 0
//     (_art.gsc, mp_la_art, mp_turbine_art). Passing 5 was an argument shape the game never
//     uses. We now always pass 0 and interpolate the fog ourselves, in the same loop as the
//     light, which also keeps the two in sync.
// ⛔⛔ WHY THE TWEAK-DVAR APPROACH DID NOTHING (the ramp ran to completion and the screen
// never changed): THE VISIONSET OWNS THE LOOK. Every map's createart script ends with
// `visionsetnaked( "<mapname>", 1 )`, and only 2 of the 12 retail maps script fog at all --
// mp_drone_art.gsc, for instance, calls no setvolfog whatever. The r_lightGrid* /
// visionstore_glowTweak* dvars are inputs the vision system consumes when the set is applied;
// poking them afterwards is overridden and does nothing visible.
//
// The right lever is to switch VISIONSET, and visionsetnaked() takes a transition time as its
// second argument (retail passes 1.0 / 3.0 / 5.0), so the gradual ramp comes free from the
// engine instead of being stepped by hand.
//
// ⭐ All 28 .vision assets ship in common_mp -- the ALWAYS-LOADED zone -- so any of them can be
// applied on any map with no per-map dependency.
surv_buy_atmosphere_reset( special )
{
    surv_atmosphere_ramp( 0, level.surv.transition_time, special );
    wait level.surv.transition_time + 0.2;

    if ( level.surv.phase != "intermission" || level.surv.game_over )
        return;

    // A final exact neutral write prevents a prior volatile palette becoming the next blend's
    // captured "normal" state. The preceding ramp keeps the transition smooth.
    surv_visual_dvar( "r_lightGridEnableTweaks", "0" );
    surv_visual_dvar( "r_filmUseTweaks", "0" );

    if ( level.surv.sun_orig > 0 )
        surv_visual_dvar( "r_lightTweakSunLight", level.surv.sun_orig );

    surv_visual_dvar( "r_lightTweakSunColor", "1 1 1 1" );
    surv_visual_dvar( "r_skyColorTemp", level.surv.sky_temp_neutral );
    surv_visual_dvar( "cg_useColorControl", "0" );
    surv_visual_dvar( "cg_colorScale", "1 1 1" );
    surv_visual_dvar( "cg_colorSaturation", "1" );
    surv_visual_dvar( "cg_colorTemp", level.surv.sky_temp_neutral );
}

surv_atmosphere_ramp( to_t, seconds, special )
{
    if ( !level.surv.enable_atmosphere )
        return;

    // Visual preset only: normal waves share storm lighting, not storm dogs/audio/mechanics.
    // Apply the same mapping on the return blend so blue fades cleanly back to buy-phase neutral.
    if ( special == "" )
        special = "storm";

    // The matching CSC performs the renderer work locally on every machine. A server-info
    // dvar reaches remote clients without importing setclientdvar or registering a clientfield.
    atmosphere_state = 0;

    if ( to_t > 0.5 )
    {
        atmosphere_state = 1;

        if ( special == "volatile" )
            atmosphere_state = 2;
        else if ( special == "storm" )
            atmosphere_state = 3;
    }

    level.surv.atmosphere_generation++;
    makedvarserverinfo( "ui_surv_atmosphere", atmosphere_state );
    makedvarserverinfo( "ui_surv_atmosphere_gen", level.surv.atmosphere_generation );

    // Renderer dvars have no built-in transition argument. Interpolate the same values that
    // produced the approved v54 look, using a generation token so a phase change cleanly
    // supersedes an older blend. This adds no HUD elements or configstrings.
    level.surv.visual_generation++;
    generation = level.surv.visual_generation;
    level.surv.sky_generation++;        // stop storm rotation while its palette is blending

    if ( seconds <= 0 )
        seconds = 0.1;

    steps = int( seconds * 10 );

    if ( steps < 1 )
        steps = 1;

    sun_from = getdvarfloat( #"r_lightTweakSunLight" );
    amb_from = getdvarfloat( #"r_lightGridIntensity" );
    contrast_from = getdvarfloat( #"r_lightGridContrast" );
    sky_temp_from = getdvarfloat( #"r_skyColorTemp" );
    sky_factor0_from = getdvarfloat( #"r_sky_intensity_factor0" );
    sky_factor1_from = getdvarfloat( #"r_sky_intensity_factor1" );
    saturation_from = getdvarfloat( #"cg_colorSaturation" );
    color_temp_from = getdvarfloat( #"cg_colorTemp" );
    sun_color_from = level.surv.visual_sun_color;
    color_scale_from = level.surv.visual_color_scale;

    sun_to = level.surv.sun_orig;
    amb_to = amb_from;
    contrast_to = contrast_from;
    sky_temp_to = level.surv.sky_temp_neutral;
    sky_factor0_to = level.surv.sky_factor0_orig_f;
    sky_factor1_to = level.surv.sky_factor1_orig_f;
    saturation_to = 1;
    color_temp_to = level.surv.sky_temp_neutral;
    sun_color_to = ( 1, 1, 1 );
    color_scale_to = ( 1, 1, 1 );
    blend_color = ( special == "volatile" || special == "storm" );

    if ( to_t > 0.5 )
    {
        sun_scale = level.surv.sun_scale;
        amb_to = level.surv.grade_ambient;
        contrast_to = level.surv.grade_contrast;
        sky_factor0_to = level.surv.sky_intensity_normal;
        sky_factor1_to = level.surv.sky_intensity_normal;

        if ( special == "volatile" )
        {
            sun_scale = level.surv.sun_scale_volatile;
            amb_to = level.surv.grade_ambient_volatile;
            contrast_to = level.surv.grade_contrast_special;
            sky_temp_to = level.surv.sky_temp_volatile;
            sky_factor0_to = level.surv.sky_intensity_volatile;
            sky_factor1_to = level.surv.sky_intensity_volatile;
            saturation_to = 0.90;
            color_temp_to = level.surv.sky_temp_volatile;
            sun_color_to = ( 0.75, 0.42, 0.34 );
            color_scale_to = ( 0.70, 0.52, 0.46 );
        }
        else if ( special == "storm" )
        {
            sun_scale = level.surv.sun_scale_storm;
            amb_to = level.surv.grade_ambient_storm;
            contrast_to = level.surv.grade_contrast_special;
            sky_temp_to = level.surv.sky_temp_storm;
            sky_factor0_to = level.surv.sky_intensity_storm;
            sky_factor1_to = level.surv.sky_intensity_storm;
            saturation_to = 0.88;
            color_temp_to = level.surv.sky_temp_storm;
            sun_color_to = ( 0.06, 0.22, 1 );
            color_scale_to = ( 0.34, 0.52, 1 );
        }

        sun_to = level.surv.sun_orig * sun_scale;
    }

    // Keep the film pipeline off. The light-grid and sky/color-control values are the only
    // channels blended here.
    surv_visual_dvar( "r_filmUseTweaks", "0" );
    surv_visual_dvar( "r_lightGridEnableTweaks", "1" );

    if ( blend_color )
        surv_visual_dvar( "cg_useColorControl", "1" );

    for ( i = 1; i <= steps; i++ )
    {
        if ( level.surv.visual_generation != generation )
            return;

        f = ( i * 1.0 ) / steps;
        surv_visual_dvar( "r_lightTweakSunLight", surv_lerp( sun_from, sun_to, f ) );
        surv_visual_dvar( "r_lightGridIntensity", surv_lerp( amb_from, amb_to, f ) );
        surv_visual_dvar( "r_lightGridContrast", surv_lerp( contrast_from, contrast_to, f ) );
        surv_visual_dvar( "r_skyColorTemp", surv_lerp( sky_temp_from, sky_temp_to, f ) );
        surv_visual_dvar( "r_sky_intensity_factor0", surv_lerp( sky_factor0_from, sky_factor0_to, f ) );
        surv_visual_dvar( "r_sky_intensity_factor1", surv_lerp( sky_factor1_from, sky_factor1_to, f ) );

        if ( blend_color )
        {
            level.surv.visual_sun_color = surv_lerp_color( sun_color_from, sun_color_to, f );
            level.surv.visual_color_scale = surv_lerp_color( color_scale_from, color_scale_to, f );
            surv_visual_dvar( "r_lightTweakSunColor", surv_color_dvar( level.surv.visual_sun_color, 1 ) );
            surv_visual_dvar( "cg_colorScale", surv_color_dvar( level.surv.visual_color_scale, 0 ) );
            surv_visual_dvar( "cg_colorSaturation", surv_lerp( saturation_from, saturation_to, f ) );
            surv_visual_dvar( "cg_colorTemp", surv_lerp( color_temp_from, color_temp_to, f ) );
        }

        wait 0.1;
    }

    if ( level.surv.visual_generation != generation )
        return;

    if ( to_t > 0.5 )
    {
        surv_grade( 1 );
        surv_sky_begin( special );
        return;
    }

    // The numeric blend approaches neutral; finish with the exact strings captured from the
    // map so custom map lighting is restored without approximation.
    level.surv.visual_sun_color = ( 1, 1, 1 );
    level.surv.visual_color_scale = ( 1, 1, 1 );

    surv_grade( 0 );
    surv_sky_restore();
}

surv_lerp( from, to, fraction )
{
    return from + ( ( to - from ) * fraction );
}

surv_lerp_color( from, to, fraction )
{
    return ( surv_lerp( from[0], to[0], fraction ),
             surv_lerp( from[1], to[1], fraction ),
             surv_lerp( from[2], to[2], fraction ) );
}

surv_color_dvar( color, alpha )
{
    value = color[0] + " " + color[1] + " " + color[2];

    if ( alpha )
        value += " 1";

    return value;
}

// COLOUR GRADE -- darker and red for the wave, normal for the buy phase.
//
// ⚠ TWO TIERS, and they are not equally reliable. Flag bits were calibrated on this exact
// RPL image (0x80 = CHEAT):
//   * r_lightGrid* are FREE (0x1000, live) -- the DARKENING will apply.
//   * r_filmUseTweaks and the r_filmTweak* colour set are CHEAT-GATED (0x80), so the RED
//     CAST only lands if cheats are enabled on the session. r_filmTweakEnable itself is
//     free (0x1000). Setting them is harmless either way -- a blocked write is ignored --
//     so this degrades to "darker but not red" rather than failing.
// Renderer dvars are client-owned. The shared Wii U script may use only setdvar(): importing
// setclientdvar makes the Wii U VM reject the entire GSC during load, even if no player ever
// executes that branch. This therefore updates the listen client/host on both platforms.
surv_visual_dvar( name, value )
{
    setdvar( name, value );
}

// Sky-box temperature is independent of the film pipeline and survives map vision ownership.
// Storm rotation uses a generation token, not endon cleanup: a wave ending can never skip the
// restore and leave a client permanently rotated/tinted for later matches.
surv_sky_begin( special )
{
    level.surv.sky_generation++;
    generation = level.surv.sky_generation;

    intensity = level.surv.sky_intensity_normal;

    if ( special == "volatile" )
    {
        intensity = level.surv.sky_intensity_volatile;
        surv_visual_dvar( "r_skyColorTemp", level.surv.sky_temp_volatile );
        surv_visual_dvar( "cg_useColorControl", "1" );
        surv_visual_dvar( "cg_colorScale", "0.70 0.52 0.46" );
        surv_visual_dvar( "cg_colorSaturation", "0.90" );
        surv_visual_dvar( "cg_colorTemp", level.surv.sky_temp_volatile );
        surv_visual_dvar( "r_sky_intensity_factor0", intensity );
        surv_visual_dvar( "r_sky_intensity_factor1", intensity );
        return;
    }

    if ( special != "storm" )
    {
        if ( level.surv.sky_rotation_orig != "" )
            surv_visual_dvar( "r_skyRotation", level.surv.sky_rotation_orig );

        if ( level.surv.sky_temp_orig != "" )
            surv_visual_dvar( "r_skyColorTemp", level.surv.sky_temp_orig );

        surv_visual_dvar( "r_sky_intensity_factor0", intensity );
        surv_visual_dvar( "r_sky_intensity_factor1", intensity );
        surv_restore_color_control();
        return;
    }

    intensity = level.surv.sky_intensity_storm;
    surv_visual_dvar( "r_skyColorTemp", level.surv.sky_temp_storm );
    surv_visual_dvar( "r_sky_intensity_factor0", intensity );
    surv_visual_dvar( "r_sky_intensity_factor1", intensity );
    surv_visual_dvar( "cg_useColorControl", "1" );
    surv_visual_dvar( "cg_colorScale", "0.34 0.52 1" );
    surv_visual_dvar( "cg_colorSaturation", "0.88" );
    surv_visual_dvar( "cg_colorTemp", level.surv.sky_temp_storm );
    thread surv_sky_rotate( generation );
}

surv_sky_rotate( generation )
{
    angle = getdvarfloat( #"r_skyRotation" );

    while ( level.surv.sky_generation == generation && level.surv.phase == "combat"
            && ( level.surv.special == "storm" || level.surv.special == "" )
            && !level.surv.game_over )
    {
        angle += level.surv.sky_rotate_step;

        if ( angle >= 360 )
            angle -= 360;

        surv_visual_dvar( "r_skyRotation", angle );
        wait 0.10;
    }
}

surv_restore_color_control()
{
    if ( level.surv.color_control_orig != "" )
        surv_visual_dvar( "cg_useColorControl", level.surv.color_control_orig );

    if ( level.surv.color_scale_orig != "" )
        surv_visual_dvar( "cg_colorScale", level.surv.color_scale_orig );

    if ( level.surv.color_saturation_orig != "" )
        surv_visual_dvar( "cg_colorSaturation", level.surv.color_saturation_orig );

    if ( level.surv.color_temp_orig != "" )
        surv_visual_dvar( "cg_colorTemp", level.surv.color_temp_orig );
}

surv_sky_restore()
{
    level.surv.sky_generation++;

    if ( isdefined( level.surv.sky_rotation_orig ) && level.surv.sky_rotation_orig != "" )
        surv_visual_dvar( "r_skyRotation", level.surv.sky_rotation_orig );

    if ( isdefined( level.surv.sky_temp_orig ) && level.surv.sky_temp_orig != "" )
        surv_visual_dvar( "r_skyColorTemp", level.surv.sky_temp_orig );

    if ( isdefined( level.surv.sky_factor0_orig ) && level.surv.sky_factor0_orig != "" )
        surv_visual_dvar( "r_sky_intensity_factor0", level.surv.sky_factor0_orig );

    if ( isdefined( level.surv.sky_factor1_orig ) && level.surv.sky_factor1_orig != "" )
        surv_visual_dvar( "r_sky_intensity_factor1", level.surv.sky_factor1_orig );

    surv_restore_color_control();
}

// ⛔⛔ THE PC BLACK SCREEN LIVED HERE. This turned the film-tweak pipeline ON
// ( r_filmUseTweaks 1 ) while setting only tint and desaturation -- brightness, contrast and
// gamma were left at whatever the engine defaults to, which on PC renders the world BLACK.
// Wii U ignored it (cheat-gated), so the same code looked harmless there for weeks.
//
// ⚠ AND IT STICKS: on a listen server these are the local client's own dvars, so once set
// they survive the match, the map change and the game restart. That is why new builds kept
// coming up black -- surv_grade_reset() below now clears them at startup, every time.
surv_grade( on )
{
    if ( !level.surv.enable_grade )
    {
        surv_grade_reset();
        return;
    }

    // SUN: scale the map's own sun intensity instead of guessing an absolute value.
    if ( !isdefined( level.surv.sun_orig ) )
        level.surv.sun_orig = getdvarfloat( #"r_lightTweakSunLight" );

    if ( !isdefined( level.surv.sun_color_orig ) )
        level.surv.sun_color_orig = getdvar( #"r_lightTweakSunColor" );

    if ( !on )
    {
        surv_visual_dvar( "r_lightGridEnableTweaks", "0" );
        surv_visual_dvar( "r_filmUseTweaks", "0" );

        if ( level.surv.sun_orig > 0 )
            surv_visual_dvar( "r_lightTweakSunLight", level.surv.sun_orig );

        if ( level.surv.sun_color_orig != "" )
            surv_visual_dvar( "r_lightTweakSunColor", level.surv.sun_color_orig );

        return;
    }

    // ⛔⛔ THE LIGHT GRID ONLY. The film pipeline ( r_filmUseTweaks and friends ) is NEVER
    // touched here again -- switching it on is what rendered PC black, and it is not needed:
    // the light grid is a plain ambient dimmer and cannot black the world out.
    sun   = level.surv.sun_scale;
    amb   = level.surv.grade_ambient;
    contr = level.surv.grade_contrast;

    if ( level.surv.special == "volatile" )
    {
        sun = level.surv.sun_scale_volatile;
        amb = level.surv.grade_ambient_volatile;
        contr = level.surv.grade_contrast_special;
    }
    else if ( level.surv.special == "storm" || level.surv.special == "" )
    {
        sun = level.surv.sun_scale_storm;
        amb = level.surv.grade_ambient_storm;
        contr = level.surv.grade_contrast_special;
    }

    if ( level.surv.sun_orig > 0 )
        surv_visual_dvar( "r_lightTweakSunLight", level.surv.sun_orig * sun );

    if ( level.surv.special == "volatile" )
        surv_visual_dvar( "r_lightTweakSunColor", "0.75 0.42 0.34 1" );
    else if ( level.surv.special == "storm" || level.surv.special == "" )
        surv_visual_dvar( "r_lightTweakSunColor", "0.06 0.22 1 1" );
    else if ( level.surv.sun_color_orig != "" )
        surv_visual_dvar( "r_lightTweakSunColor", level.surv.sun_color_orig );

    surv_visual_dvar( "r_lightGridEnableTweaks", "1" );
    surv_visual_dvar( "r_lightGridIntensity", amb );
    surv_visual_dvar( "r_lightGridContrast", contr );
}

// Put the renderer back exactly as it was found. Called at startup as well as on wave end,
// because these dvars outlive the match on a listen server.
surv_grade_reset()
{
    surv_visual_dvar( "r_lightGridEnableTweaks", "0" );
    surv_visual_dvar( "r_filmUseTweaks", "0" );
    surv_visual_dvar( "r_filmTweakEnable", "0" );
    surv_visual_dvar( "r_filmTweakBrightness", "0" );
    surv_visual_dvar( "r_filmTweakContrast", "1" );
    surv_visual_dvar( "r_filmTweakGamma", "1" );
    surv_visual_dvar( "r_filmTweakDesaturation", "0" );

    if ( isdefined( level.surv.sun_orig ) && level.surv.sun_orig > 0 )
        surv_visual_dvar( "r_lightTweakSunLight", level.surv.sun_orig );

    if ( isdefined( level.surv.sun_color_orig ) && level.surv.sun_color_orig != "" )
        surv_visual_dvar( "r_lightTweakSunColor", level.surv.sun_color_orig );

    if ( isdefined( level.surv.sky_rotation_orig ) && level.surv.sky_rotation_orig != "" )
        surv_visual_dvar( "r_skyRotation", level.surv.sky_rotation_orig );

    if ( isdefined( level.surv.sky_temp_orig ) && level.surv.sky_temp_orig != "" )
        surv_visual_dvar( "r_skyColorTemp", level.surv.sky_temp_orig );

    if ( isdefined( level.surv.sky_factor0_orig ) && level.surv.sky_factor0_orig != "" )
        surv_visual_dvar( "r_sky_intensity_factor0", level.surv.sky_factor0_orig );

    if ( isdefined( level.surv.sky_factor1_orig ) && level.surv.sky_factor1_orig != "" )
        surv_visual_dvar( "r_sky_intensity_factor1", level.surv.sky_factor1_orig );

    if ( isdefined( level.surv.color_control_orig ) )
        surv_restore_color_control();
}

// The storm visionset. Until one is chosen, cycle the candidates one per wave and print the
// name, so a single match evaluates all of them instead of costing a boot each.
// ⛔ default_night is deliberately NOT a candidate: it is the NVG set and reads green.
// Live visionset cycler. visionsetnaked() is SERVER-WIDE, not per-player, so whoever presses
// jump changes it for everyone -- which is what you want when judging a look together.
// ⚠ dev tool. It shares the jump button with the shop menu's exit, so it must be off before
// vendors come back on.

// -------------------------------------------------------------------------------------
// AMBIENCE
// -------------------------------------------------------------------------------------
// Runs for the duration of a combat phase only. Aliases are drawn from the verified list
// (each one appears as a literal play*() argument somewhere in the genuine MP corpus).
surv_combat_ambience()
{
    level endon( "surv_wave_end" );
    level endon( "game_ended" );

    surv_play_2d( level.surv.snd_thunder );

    for ( ;; )
    {
        // thicker weather: roughly twice as often as before, and a wind gust every time
        wait randomintrange( 5, 11 );
        surv_play_2d( level.surv.snd_wind );

        r = randomint( 100 );

        if ( r < 35 )
        {
            surv_play_2d( level.surv.snd_thunder_far );
            level thread surv_lightning_flash();
        }
        else if ( r < 60 )
            surv_play_2d( level.surv.snd_wind );
        else if ( r < 80 )
            surv_play_2d( level.surv.snd_crunch );
        else
            surv_play_2d( level.surv.snd_heartbeat );
    }
}

// Drives the client music state machine. UNDERSCORE is the engine's own idle default (see
// set_music_on_player), so it is what we return to for the buy phase.
surv_music( state )
{
    // Custom streamed aliases own music in this build; do not layer stock music over them.
    if ( level.surv.custom_audio || level.surv.radio_audio_active )
        state = "SILENT";

    foreach ( p in level.players )
    {
        if ( !isdefined( p ) || !isplayer( p ) || p is_bot() )
            continue;

        p maps\mp\gametypes\_globallogic_audio::set_music_on_player( state );
    }
}

// These are non-looping MP sound aliases, not stock music-state names. Each listener hears
// exactly one local copy. Replacing a track cancels its predecessor without replay on spawn.
surv_custom_track( alias, radio_priority, keep_previous )
{
    // Preserve a shared recording/song across waves. A true match ending still takes over.
    if ( level.surv.radio_audio_active && !level.surv.game_over
         && ( !isdefined( radio_priority ) || !radio_priority ) )
        return;

    surv_music( "SILENT" );
    foreach ( p in level.players )
    {
        if ( !isdefined( p ) || !isplayer( p ) || p is_bot() )
            continue;

        if ( isdefined( p.surv_radio_tail ) )
        {
            p stoplocalsound( p.surv_radio_tail );
            p.surv_radio_tail = undefined;
        }
        if ( isdefined( p.surv_custom_track ) )
        {
            if ( isdefined( keep_previous ) && keep_previous )
                p.surv_radio_tail = p.surv_custom_track;
            else
                p stoplocalsound( p.surv_custom_track );
        }

        p.surv_custom_track = alias;
        p playlocalsound( alias );
    }
}

surv_operational_start()
{
    self endon( "disconnect" );
    level endon( "game_ended" );
    // Stock spawn music begins during prematch, not after its countdown finishes.
    // This watcher starts in the spawn hook, before stock announces spawned_player.
    self waittill( "spawned_player" );
    if ( level.surv.wave > 0 || level.surv.game_over )
        return;
    self maps\mp\gametypes\_globallogic_audio::set_music_on_player( "SILENT" );
    if ( isdefined( self.surv_custom_track ) )
        self stoplocalsound( self.surv_custom_track );
    self.surv_custom_track = "ub_operational_start";
    self playlocalsound( self.surv_custom_track );
}

// A heartbeat alias is a single pulse in stock MP, not a cancellable loop. Repeating short
// local pulses gives us a clean stop condition without leaving an attached sound entity alive.
surv_alive_human_count()
{
    alive = 0;

    foreach ( p in level.players )
    {
        if ( isdefined( p ) && isplayer( p ) && !p is_bot() && isalive( p )
             && !( isdefined( p.surv_down ) && p.surv_down ) )
            alive++;
    }

    return alive;
}

surv_last_alive_heartbeat()
{
    self endon( "disconnect" );
    self endon( "death" );
    level endon( "surv_wave_end" );
    level endon( "game_ended" );

    while ( level.surv.phase == "combat" && !level.surv.game_over && isalive( self )
            && !( isdefined( self.surv_down ) && self.surv_down )
            && surv_alive_human_count() == 1 )
    {
        self playlocalsound( level.surv.snd_heartbeat );
        wait 1.25;
    }
}

// Only a real multiplayer transition from two-or-more living humans to one triggers this.
// Returning to two clears the latch, so a later genuine transition may announce again.
surv_last_alive_watch()
{
    level endon( "surv_wave_end" );
    level endon( "game_ended" );

    if ( surv_human_count() < 2 )
        return;

    previous = surv_alive_human_count();
    announced = 0;

    for ( ;; )
    {
        wait 0.2;

        if ( level.surv.phase != "combat" || level.surv.game_over )
            return;

        current = surv_alive_human_count();

        if ( current == 1 && previous > 1 && !announced )
        {
            announced = 1;
            maps\mp\gametypes\_globallogic_audio::leaderdialog( "last_alive", "allies" );
            surv_music( "mus_last_stand" );

            foreach ( p in level.players )
            {
                if ( isdefined( p ) && isplayer( p ) && !p is_bot() && isalive( p )
                     && !( isdefined( p.surv_down ) && p.surv_down ) )
                    p thread surv_last_alive_heartbeat();
            }
        }
        else if ( current > 1 && announced )
        {
            announced = 0;

            if ( isdefined( level.surv.current_wave_music ) )
                surv_music( level.surv.current_wave_music );
        }

        previous = current;
    }
}

surv_play_2d( alias )
{
    foreach ( p in level.players )
    {
        if ( !isdefined( p ) || !isplayer( p ) || p is_bot() )
            continue;

        p playlocalsound( alias );
    }
}

// ---- UNREACHABLE SPOT (glitch spot) --------------------------------------------------------
// Continuously remember each player's last origin that at least one living dog can path to.
// Outside a Hardpoint mission, three seconds without such a verdict returns the player to that
// exact known-good origin. During a Hardpoint, authored objectives get extra tolerance because
// some sites are intentionally awkward for dogs; the old periodic health penalty is retained.
surv_glitch_watch()
{
    level endon( "surv_wave_end" );
    level endon( "game_ended" );

    foreach ( p in level.players )
    {
        if ( isdefined( p ) && isplayer( p ) && !p is_bot() && isalive( p ) )
        {
            p.lastbestloc = p.origin;
            p.surv_last_seen_ms = gettime();
            p.surv_last_glitch_act_ms = 0;
        }
    }

    for ( ;; )
    {
        wait level.surv.glitch_period;

        dogs = getentarray( "attack_dog", "targetname" );

        foreach ( p in level.players )
        {
            if ( !isdefined( p ) || !isplayer( p ) || p is_bot() || !isalive( p ) )
                continue;

            if ( isdefined( p.surv_down ) && p.surv_down )
                continue;

            if ( !isdefined( p.lastbestloc ) )
                p.lastbestloc = p.origin;

            if ( !isdefined( p.surv_last_seen_ms ) )
                p.surv_last_seen_ms = gettime();

            reachable = 0;
            has_dog = 0;

            foreach ( d in dogs )
            {
                if ( !isdefined( d ) || !isalive( d ) )
                    continue;

                has_dog = 1;

                if ( findpath( d.origin, p.origin, d, 1, 0 ) )
                {
                    reachable = 1;
                    break;
                }
            }

            // With no live dog there is no meaningful visibility verdict. Do not let an empty
            // interval age into an instant correction when the next spawn enters the map.
            if ( !has_dog )
            {
                p.surv_last_seen_ms = gettime();
                continue;
            }

            if ( reachable )
            {
                p.lastbestloc = p.origin;
                p.surv_last_seen_ms = gettime();
                continue;
            }

            if ( gettime() - p.surv_last_seen_ms < level.surv.glitch_timeout_ms )
                continue;

            hp_active = ( isdefined( level.surv.hp_showing ) && level.surv.hp_showing );

            if ( hp_active )
            {
                if ( !isdefined( p.surv_last_glitch_act_ms )
                     || gettime() - p.surv_last_glitch_act_ms >= level.surv.glitch_timeout_ms )
                {
                    p.surv_last_glitch_act_ms = gettime();
                    p playlocalsound( level.surv.snd_deny );
                    p iprintln( "^1NO COVER FROM THE PACK. ^7You are bleeding out" );
                    p surv_glitch_bleed();
                }

                continue;
            }

            p setorigin( p.lastbestloc );
            p playlocalsound( level.surv.snd_deny );
            p.surv_last_seen_ms = gettime();
            p iprintln( "^1You can't escape them" );
        }
    }
}

// Health drain while a player stands somewhere no dog can path to. It stops the moment they
// are reachable again, and it can take them down but never leaves them at exactly 0 by
// surprise -- the last tick kills outright so the normal death path runs.
surv_glitch_bleed()
{
    self endon( "disconnect" );
    self endon( "death" );

    dmg = int( self.maxhealth * 0.12 );

    if ( dmg < 10 )
        dmg = 10;

    if ( self.health <= dmg )
    {
        self dodamage( self.health + 10, self.origin );
        return;
    }

    self dodamage( dmg, self.origin );
}

// (kept: no longer called by the glitch check, but useful if we ever want the move-back)
// Flawless tracking without a damage callback: a player whose health dips below max at any
// point this wave has been hit.
surv_flawless_watch()
{
    level endon( "surv_wave_end" );
    level endon( "game_ended" );

    for ( ;; )
    {
        wait 0.25;

        foreach ( p in level.players )
        {
            if ( !isdefined( p ) || !isplayer( p ) || p is_bot() || !isalive( p ) )
                continue;

            if ( p.health < p.maxhealth )
                p.surv_hurt = 1;
        }
    }
}

// -------------------------------------------------------------------------------------
// ANNOUNCE / UTILITY
// -------------------------------------------------------------------------------------
// ⛔⛔ CONFIGSTRING LAW: notifymessage() TEXT IS A CONFIGSTRING, exactly like settext().
// EVERY STRING PASSED HERE MUST BE A CONSTANT. A number in an announcement burns one of the
// 488 slots per distinct value and never gives it back -- that is what threw the player out
// of the game at wave 6. Numbers go to iprintln(), which is a server command and costs none.
surv_announce( title, subtitle, color, line3 )
{
    foreach ( p in level.players )
    {
        if ( !isdefined( p ) || !isplayer( p ) || p is_bot() )
            continue;

        nd = spawnstruct();
        nd.titletext  = title;
        nd.notifytext = subtitle;

        // ⛔ NEVER set nd.notifytext2: the stock notify never CLEARS that line, so it stays
        // on screen after the message and the next announcement overwrites it in place.
        // Anything that needs a third line goes to iprintln instead.
        if ( isdefined( line3 ) )
            p iprintln( "^3" + line3 );
        nd.duration   = 5;
        nd.color      = color;
        nd.glowcolor  = ( 0, 0, 0 );
        p notifymessage( nd );
        p surv_update_hud();
    }
}

surv_ground( origin )
{
    trace = bullettrace( origin + ( 0, 0, 40 ), origin - ( 0, 0, 300 ), 0, undefined );
    return trace["position"];
}

surv_clear_enemies()
{
    foreach ( d in getentarray( "attack_dog", "targetname" ) )
    {
        if ( isdefined( d ) )
            d delete();
    }

}

// -------------------------------------------------------------------------------------
// GAME OVER  --  every human dead at once ends the run
// -------------------------------------------------------------------------------------
surv_all_down_watcher()
{
    level endon( "game_ended" );

    // backstop only -- surv_check_all_down() ends the game the instant the last human
    // dies. This catches the cases a death hook cannot, e.g. the last one DISCONNECTING.
    wait 10;

    for ( ;; )
    {
        wait 1;

        if ( level.surv.game_over )
            return;

        humans = 0;
        down   = 0;
        pending_self_revive = 0;

        foreach ( p in level.players )
        {
            if ( !isdefined( p ) || !isplayer( p ) || p is_bot() )
                continue;

            humans++;

            if ( isdefined( p.surv_down ) && p.surv_down )
                down++;

            if ( isdefined( p.surv_self_reviving ) && p.surv_self_reviving )
                pending_self_revive++;
        }

        if ( humans > 0 && down == humans && pending_self_revive == 0 )
        {
            level thread surv_begin_game_over();
            return;
        }
    }
}

surv_first_human()
{
    foreach ( p in level.players )
    {
        if ( isdefined( p ) && isplayer( p ) && !p is_bot() )
            return p;
    }

    return undefined;
}

surv_exfil_should_offer( completed_wave )
{
    if ( level.surv.exfil_every <= 0 )
        return false;

    if ( completed_wave <= 0 )
        return false;

    return completed_wave % level.surv.exfil_every == 0;
}

surv_exfil_offer( completed_wave )
{
    level endon( "game_ended" );
    wait 0.5;

    if ( level.surv.phase != "intermission" || level.surv.game_over
         || !surv_exfil_should_offer( completed_wave ) )
        return;

    if ( !isdefined( level.surv.exfil_spots ) || level.surv.exfil_spots.size == 0 )
    {
        iprintln( "^7Extraction could not find this map's S&D pickup location" );
        return;
    }

    surv_exfil_clear_offer( 0, 0 );
    if ( level.surv.exfil_spot_last < 0 )
        spot_index = randomint( level.surv.exfil_spots.size );
    else
        spot_index = ( level.surv.exfil_spot_last + 1 ) % level.surv.exfil_spots.size;

    level.surv.exfil_spot_last = spot_index;
    spot = level.surv.exfil_spots[spot_index];
    ground = surv_ground( spot );

    ring = undefined;

    if ( isdefined( level.surv.fx_exfil_ring ) )
    {
        surface = surv_vendor_surface( ground );
        ring = spawnfx( level.surv.fx_exfil_ring, surface.position, surface.forward, surface.right );
        triggerfx( ring );
    }

    terminal = spawnstruct();
    terminal.type = "exfil";
    terminal.id = level.surv.exfil_id + 1;
    terminal.origin = ground;
    terminal.ent = ring;
    terminal.active = 1;
    terminal.prompt = "^7Press [{+activate}] to vote for extraction";
    terminal.voted_prompt = "^7Extraction vote recorded. Waiting for squad";
    level.surv.exfil_id = terminal.id;
    level.surv.exfil_terminal = terminal;

    level thread surv_exfil_flyby( terminal );
}

surv_exfil_clear_offer( fly_away, keep_heli )
{
    if ( isdefined( level.surv.exfil_terminal ) )
    {
        level.surv.exfil_terminal.active = 0;

        if ( isdefined( level.surv.exfil_terminal.ent ) )
            level.surv.exfil_terminal.ent delete();
    }

    level.surv.exfil_terminal = undefined;

    if ( isdefined( level.surv.exfil_heli ) && !keep_heli )
    {
        heli = level.surv.exfil_heli;
        level.surv.exfil_heli = undefined;

        if ( isdefined( fly_away ) && fly_away )
            level thread surv_exfil_depart_unclaimed( heli );
        else
        {
            heli notify( "leaving" );
            heli delete();
        }
    }
}

surv_exfil_route( centre, distance_out )
{
    route = spawnstruct();
    yaw = randomint( 360 );
    direction = anglestoforward( ( 0, yaw, 0 ) );
    // Keep the aircraft relative to the local S&D pickup rather than the map-wide minimum
    // flight ceiling, which put it too high to read as an extraction vehicle.
    fly_z = centre[2] + level.surv.exfil_fly_height;

    mid = ( centre[0], centre[1], fly_z );
    route.start = mid - direction * distance_out;
    route.finish = mid;
    route.angles = vectortoangles( route.finish - route.start );
    route.path = surv_exfil_path( route.start, route.finish );
    route.finish = route.path[route.path.size - 1];

    return route;
}

surv_exfil_path( start, finish )
{
    path = maps\mp\killstreaks\_airsupport::gethelipath( start, finish );
    if ( !isdefined( path ) || path.size == 0 )
    {
        path = [];
        path[0] = finish;
    }
    // Keep the stock no-fly-zone-adjusted endpoint, never append a lower unsafe target.
    return path;
}

surv_exfil_flight( path )
{
    // Only one path worker owns this aircraft, including a vote made during its approach.
    self notify( "surv_exfil_path" );
    self endon( "surv_exfil_path" );
    self endon( "leaving" );
    self.surv_exfil_at_finish = 0;
    self maps\mp\killstreaks\_airsupport::followpath( path, undefined, 1 );
    self.surv_exfil_at_finish = 1;
}

surv_spawn_exfil_heli( owner, route )
{
    heli = spawnhelicopter( owner, route.start, route.angles, "heli_supplydrop_mp", "veh_t6_drone_supply" );

    if ( !isdefined( heli ) )
        return undefined;

    heli.team = "allies";
    heli setteam( "allies" );
    heli.health = 999999;
    heli.surv_exfil_at_finish = 0;
    heli setmaxpitchroll( 18, 25 );
    heli setspeed( 110, 45 );
    heli playsound( "veh_supply_drop" );
    return heli;
}

surv_exfil_flyby( terminal )
{
    level endon( "game_ended" );
    owner = surv_first_human();

    if ( !isdefined( owner ) || !isdefined( terminal ) || !terminal.active )
        return;

    route = surv_exfil_route( terminal.origin, level.surv.exfil_fly_dist );
    heli = surv_spawn_exfil_heli( owner, route );

    if ( !isdefined( heli ) )
        return;

    level.surv.exfil_heli = heli;
    heli thread surv_exfil_flight( route.path );
    surv_pilot_dialog( "attackheli_approach" );

    for ( i = 0; i < 400 && isdefined( heli ) && distance( heli.origin, route.finish ) > 180; i++ )
        wait 0.05;

    if ( isdefined( heli ) && isdefined( terminal ) && terminal.active && !level.surv.game_over )
    {
        heli playsound( level.surv.snd_radio );
        heli setspeed( 35, 20 );
    }
}

surv_exfil_depart_route( start, angles, distance_out )
{
    route = spawnstruct();
    direction = anglestoforward( ( 0, angles[1], 0 ) );
    route.start = start;
    fly_z = getminimumflyheight();
    if ( fly_z < start[2] + level.surv.exfil_climb_min )
        fly_z = start[2] + level.surv.exfil_climb_min;
    if ( fly_z > start[2] + level.surv.exfil_climb_max )
        fly_z = start[2] + level.surv.exfil_climb_max;
    // Gain clearance early while advancing, then continue outward at the higher altitude.
    climb = start + direction * 900;
    climb = ( climb[0], climb[1], fly_z );
    ascent = surv_exfil_path( start, climb );
    route.path = [];
    altitude = start[2];
    foreach ( point in ascent )
    {
        if ( point[2] > altitude )
            altitude = point[2];
        route.path[route.path.size] = ( point[0], point[1], altitude );
    }
    climb = route.path[route.path.size - 1];
    if ( fly_z < climb[2] )
        fly_z = climb[2];
    route.finish = start + direction * distance_out;
    route.finish = ( route.finish[0], route.finish[1], fly_z );
    route.angles = vectortoangles( route.finish - route.start );
    onward = surv_exfil_path( climb, route.finish );
    foreach ( point in onward )
    {
        if ( point[2] > fly_z )
            fly_z = point[2];
        route.path[route.path.size] = ( point[0], point[1], fly_z );
    }
    route.finish = route.path[route.path.size - 1];

    return route;
}

surv_exfil_depart_unclaimed( heli )
{
    level endon( "game_ended" );

    if ( !isdefined( heli ) )
        return;

    surv_pilot_dialog( "attackheli_leave" );
    route = surv_exfil_depart_route( heli.origin, heli.angles, level.surv.exfil_fly_dist * 1.25 );
    heli setspeed( 85, 28 );
    heli thread surv_exfil_flight( route.path );

    for ( i = 0; i < 400 && isdefined( heli ) && distance( heli.origin, route.finish ) > 350; i++ )
        wait 0.05;

    if ( isdefined( heli ) )
    {
        heli notify( "leaving" );
        heli delete();
    }
}

// Stock helicopter VO is assembled from the current faction prefix and a pilot number. Exfil
// matters to the whole squad, so every human receives the same radio call locally exactly once.
surv_pilot_dialog( stem )
{
    if ( !isdefined( level.teamprefix["allies"] ) )
        return;

    alias = level.teamprefix["allies"] + "0_" + stem;

    foreach ( p in level.players )
    {
        if ( isdefined( p ) && isplayer( p ) && !p is_bot() )
            p playlocalsound( alias );
    }
}

surv_exfil_vote( player, terminal )
{
    if ( level.surv.game_over || level.surv.phase != "intermission"
         || !isdefined( player ) || !isalive( player ) || !isdefined( terminal )
         || !terminal.active || terminal != level.surv.exfil_terminal )
        return;

    if ( isdefined( player.surv_exfil_vote ) && player.surv_exfil_vote == terminal.id )
        return;

    player.surv_exfil_vote = terminal.id;
    player playlocalsound( level.surv.snd_supply_buy );
    iprintln( "^7" + player.name + " voted to extract (" + surv_exfil_vote_count( terminal.id ) + ")" );

    if ( surv_exfil_unanimous( terminal.id ) )
        level thread surv_begin_exfil( terminal.origin );
}

surv_exfil_vote_count( id )
{
    humans = 0;
    votes = 0;

    foreach ( p in level.players )
    {
        if ( !isdefined( p ) || !isplayer( p ) || p is_bot() || !isalive( p ) )
            continue;

        humans++;

        if ( isdefined( p.surv_exfil_vote ) && p.surv_exfil_vote == id )
            votes++;
    }

    return votes + "/" + humans;
}

surv_exfil_unanimous( id )
{
    humans = 0;
    votes = 0;

    foreach ( p in level.players )
    {
        if ( !isdefined( p ) || !isplayer( p ) || p is_bot() || !isalive( p ) )
            continue;

        humans++;

        if ( isdefined( p.surv_exfil_vote ) && p.surv_exfil_vote == id )
            votes++;
    }

    return humans > 0 && votes == humans;
}

surv_exfil_camera_follow( camera, heli )
{
    level endon( "game_ended" );
    camera endon( "surv_exfil_camera_stop" );

    while ( isdefined( camera ) && isdefined( heli ) )
    {
        forward = anglestoforward( ( 0, heli.angles[1], 0 ) );
        camera.origin = heli.origin - forward * 340 + ( 0, 0, 190 );
        camera.angles = vectortoangles( ( heli.origin + ( 0, 0, 25 ) ) - camera.origin );
        wait 0.05;
    }
}

surv_begin_exfil( origin )
{
    level endon( "game_ended" );

    if ( level.surv.game_over || level.surv.exfil_departing )
        return;

    level.surv.exfil_departing = 1;
    surv_prepare_ending();
    heli = level.surv.exfil_heli;
    surv_exfil_clear_offer( 0, 1 );
    surv_announce( "EXTRACTION CONFIRMED", "", ( 1, 1, 1 ) );
    maps\mp\gametypes\_globallogic_audio::leaderdialog( "mission_success", "allies" );
    surv_play_2d( level.surv.snd_secret );
    wait 1.5;
    level notify( "cancel_notify" );

    owner = surv_first_human();

    if ( !isdefined( heli ) && isdefined( owner ) )
    {
        arrival = surv_exfil_route( origin, level.surv.exfil_fly_dist );
        heli = surv_spawn_exfil_heli( owner, arrival );
    }

    if ( !isdefined( heli ) )
    {
        foreach ( p in level.players )
        {
            if ( isdefined( p ) && isplayer( p ) && !p is_bot() )
            {
                p [[ level.spawnintermission ]]( 1 );
                p thread surv_result_card( "allies", 0, undefined );
            }
        }
        wait level.surv.end_result_time;
        level thread maps\mp\gametypes\_globallogic::endgame( "allies", game["strings"]["enemies_eliminated"] );
        return;
    }

    route = surv_exfil_depart_route( heli.origin, heli.angles, level.surv.exfil_fly_dist * 1.5 );
    heli setspeed( 95, 30 );
    camera = spawn( "script_model", heli.origin );
    camera setmodel( "tag_origin" );
    level thread surv_exfil_camera_follow( camera, heli );

    foreach ( p in level.players )
    {
        if ( !isdefined( p ) || !isplayer( p ) || p is_bot() )
            continue;

        p closemenu();
        p closeingamemenu();
        p [[ level.spawnintermission ]]( 1 );
        p freezecontrols( 1 );
        p disableweapons();
        p camerasetposition( camera );
        p camerasetlookat( heli );
        p cameraactivate( 1 );
        p thread surv_result_card( "allies", 0, undefined );
    }

    surv_music( "mus_victory" );
    surv_pilot_dialog( "attackheli_leave" );
    deadline = gettime() + int( ( level.surv.exfil_escape_time + level.surv.end_result_time ) * 1000 );
    heli thread surv_exfil_flight( route.path );
    for ( i = 0; i < level.surv.exfil_escape_time * 20 && isdefined( heli )
          && !heli.surv_exfil_at_finish && distance( heli.origin, route.finish ) > 150; i++ )
        wait 0.05;

    surv_music( "UNDERSCORE" );

    foreach ( p in level.players )
    {
        if ( !isdefined( p ) || !isplayer( p ) || p is_bot() )
            continue;

        p cameraactivate( 0 );
        // spawnintermission already placed the player at the map's authored overview.
        // Stay frozen there with results visible instead of watching a stationary aircraft.
    }

    if ( isdefined( camera ) )
    {
        camera notify( "surv_exfil_camera_stop" );
        camera delete();
    }

    if ( isdefined( heli ) )
    {
        heli notify( "leaving" );
        heli delete();
    }

    while ( gettime() < deadline )
        wait 0.1;

    level thread maps\mp\gametypes\_globallogic::endgame( "allies", game["strings"]["enemies_eliminated"] );
}

surv_prepare_ending()
{
    level.surv.game_over = 1;
    level.surv.phase = "ending";
    level notify( "surv_end_presentation" );
    level notify( "surv_vote_end" );
    surv_clear_wave_radio();
    surv_clear_all_revive_terminals();
    surv_finish_stats();
    if ( level.surv.custom_audio )
        surv_custom_track( "ub_final_dissonance" );
    surv_hide_countdown();
    surv_clear_enemies();
    surv_vendors_hide();
    thread surv_pap_depart();
    surv_atmosphere_ramp( 0, 2, level.surv.special );
    surv_hide_end_readouts();
}

surv_hide_end_readouts()
{
    foreach ( p in level.players )
    {
        if ( !isdefined( p ) || !isplayer( p ) || p is_bot() )
            continue;

        p surv_hide_player_end_readouts();
    }
}

surv_hide_player_end_readouts()
{
    if ( isdefined( self.surv_hud_perks ) )
    {
        foreach ( perk_hud in self.surv_hud_perks )
            perk_hud.alpha = 0;
    }
    if ( isdefined( self.surv_hud_pap ) )
        self.surv_hud_pap.alpha = 0;
    if ( isdefined( self.surv_hud_cd_lbl ) )
        self.surv_hud_cd_lbl.alpha = 0;
    if ( isdefined( self.surv_hud_cd ) )
        self.surv_hud_cd.alpha = 0;
    if ( isdefined( self.surv_hud_armor ) )
        self.surv_hud_armor.alpha = 0;
    if ( isdefined( self.surv_hud_double_points ) )
        self.surv_hud_double_points.alpha = 0;
    if ( isdefined( self.surv_hud_prompt ) )
        self.surv_hud_prompt.alpha = 0;
    if ( isdefined( self.surv_hud_prompt_bg ) )
        self.surv_hud_prompt_bg.alpha = 0;
}

// Freeze at defeat/exfil confirmation, not after the cinematic. The fallback in the outcome
// callback also covers a host ending K9 manually. No team scores are repurposed for results.
surv_finish_stats()
{
    if ( level.surv.result_seconds >= 0 )
        return;

    level.surv.result_seconds = int( ( gettime() - level.surv.play_start_time ) / 1000 );
}

surv_result_text( font, size, x, y )
{
    elem = self createfontstring( font, size );
    elem setpoint( "TOP", "TOP", x, y );
    elem.color = ( 1, 1, 1 );
    elem.hidewheninmenu = 0;
    elem.archived = 0;
    elem.immunetodemogamehudsettings = 1;
    elem.immunetodemofreecamera = 1;
    elem.sort = 10;
    elem.alpha = 0;
    elem fadeovertime( 0.5 );
    elem.alpha = 1;
    return elem;
}

surv_result_card( winner, isround, endreasontext )
{
    // Only K9 installs this callback; stock round transitions still use the original routine.
    if ( isround || !isdefined( level.surv ) )
    {
        self maps\mp\gametypes\_hud_message::teamoutcomenotify( winner, isround, endreasontext );
        return;
    }

    self endon( "disconnect" );
    // The same card spans the flight and stock postgame. Never allocate a duplicate set.
    if ( isdefined( self.surv_result_active ) && self.surv_result_active )
        return;
    self.surv_result_active = 1;
    self.surv_shopping = 0;
    self notify( "surv_shop_closed" );
    self notify( "reset_outcome" );
    surv_finish_stats();

    notify_deadline = gettime() + 2000;
    while ( isdefined( self.doingnotify ) && self.doingnotify && gettime() < notify_deadline )
        wait 0.05;

    self endon( "reset_outcome" );
    // surv_end_presentation/game_ended has stopped shop writers. Free nine elements BEFORE
    // allocating eight results elements: even a fully equipped player stays below the old cap.
    if ( isdefined( self.surv_menu ) )
    {
        self.surv_menu.border destroy();
        self.surv_menu.bg destroy();
        self.surv_menu.title destroy();
        foreach ( row in self.surv_menu.rows )
            row destroy();
        self.surv_menu = undefined;
    }
    self maps\mp\gametypes\_globallogic_ui::freegameplayhudelems();
    self surv_hide_player_end_readouts();
    if ( isdefined( self.surv_hud_perks ) )
    {
        foreach ( perk_hud in self.surv_hud_perks )
            perk_hud destroy();
        self.surv_hud_perks = [];
    }

    title_size = 3.0;
    value_size = 2.5;
    label_size = 1.3;
    spacing = 170;
    label_y = 125;
    value_y = 162;
    if ( self issplitscreen() )
    {
        title_size = 2.0;
        value_size = 1.8;
        label_size = 1.0;
        spacing = 135;
        label_y = 95;
        value_y = 123;
    }

    title = self surv_result_text( "extrabig", title_size, 0, 30 );
    if ( winner == "allies" )
        title settext( "EXTRACTION COMPLETE" );
    else
        title settext( "GAME OVER" );
    title setcod7decodefx( 200, 60000, 600 );

    labels = [];
    labels[0] = self surv_result_text( "objective", label_size, -spacing, label_y );
    labels[0] settext( "WAVES COMPLETED" );
    labels[1] = self surv_result_text( "objective", label_size, 0, label_y );
    labels[1] settext( "TIME PLAYED" );
    labels[2] = self surv_result_text( "objective", label_size, spacing, label_y );
    labels[2] settext( "TOTAL DOGS KILLED" );

    values = [];
    values[0] = self surv_result_text( "default", value_size, -spacing, value_y );
    values[0].label = &"";
    values[0] setvalue( level.surv.completed_waves );
    // Frozen M:SS using two numeric elements and constant labels, never numeric settext().
    values[1] = self surv_result_text( "default", value_size, 0, value_y );
    values[1] setpoint( "TOPRIGHT", "TOP", -4, value_y );
    values[1].label = &"";
    values[1] setvalue( int( level.surv.result_seconds / 60 ) );
    values[2] = self surv_result_text( "default", value_size, 0, value_y );
    values[2] setpoint( "TOPLEFT", "TOP", -4, value_y );
    seconds = level.surv.result_seconds % 60;
    if ( seconds < 10 )
        values[2].label = &":0";
    else
        values[2].label = &":";
    values[2] setvalue( seconds );
    values[3] = self surv_result_text( "default", value_size, spacing, value_y );
    values[3].label = &"";
    values[3] setvalue( level.surv.total_dogs_killed );

    // Stock displaygameend chooses victory/defeat music after launching this thread. Silence
    // that state here without restarting our finale, which already began at exfil/defeat.
    if ( level.surv.custom_audio && !self is_bot() )
    {
        self maps\mp\gametypes\_globallogic_audio::set_music_on_player( "SILENT" );
        if ( !isdefined( self.surv_custom_track ) || self.surv_custom_track != "ub_final_dissonance" )
        {
            if ( isdefined( self.surv_custom_track ) )
                self stoplocalsound( self.surv_custom_track );
            self.surv_custom_track = "ub_final_dissonance";
            self playlocalsound( self.surv_custom_track );
        }
    }
    // Match the stock ownership/lifetime: reset_outcome destroys every element; disconnect
    // releases client HUD automatically. No endon("death") cleanup trap.
    self thread maps\mp\gametypes\_hud_message::resetoutcomenotify( labels, values, title );
}

surv_begin_game_over()
{
    level endon( "game_ended" );

    if ( level.surv.game_over )
        return;

    surv_prepare_ending();
    surv_exfil_clear_offer( 0, 0 );
    surv_music( "mus_defeat" );
    maps\mp\gametypes\_globallogic_audio::leaderdialog( "mission_failure", "allies" );
    surv_hide_end_readouts();
    wait level.surv.end_result_time;
    level thread maps\mp\gametypes\_globallogic::endgame( "axis", game["strings"]["enemies_eliminated"] );
}

// =====================================================================================
// VENDORS + SHOP
// =====================================================================================
// Was a separate script (the `res` SPT slot) purely because no stock gametype slot was big
// enough to hold both halves. Shipping as our own zone under our own gametype name removed
// that limit, so it is merged in here and every former cross-script call is now local.
// =====================================================================================

// -------------------------------------------------------------------------------------
// SETUP
// -------------------------------------------------------------------------------------
// Reachability probe. Cheap, and the only way to confirm the library actually linked --
// an import resolves at LOAD, so a successful call proves the whole script linked, not just
// this function.
// Library-local diagnostic.
// ⚠ THIS USED TO BE UNGATED. It overwrote every player's MONEY HUD element with its trace
// text and then `wait 0.5`, on every one of its ~15 call sites -- so the money readout was
// replaced by "b2 array" / "m3 objid ..." and vendor init stalled for seconds. Now it obeys
// level.surv.dbg like surv_dbg does, never touches a HUD element that belongs to something
// else, and never yields. With dbg = 0 every call below is a no-op.
surv_vendor_init()
{
    level endon( "game_ended" );

    surv_build_catalogs();

    origins = surv_get_flag_origins();

    // Each station uses its dedicated fastfile material for both the floating marker and compass.
    level.surv_vendors = [];
    surv_make_vendor( origins["_b"], "armory",   "ARMORY",      "armory_hud_ub", "armory_hud_ub" );
    surv_make_vendor( origins["_a"], "supplies", "SUPPLIES",    "supplies_hud_ub", "supplies_hud_ub" );
    surv_make_vendor( origins["_c"], "perks",    "PERK VENDOR", "perk_hud_ub", "perk_hud_ub" );

    surv_vendors_show();
}

// Domination flag triggers exist on any dom-capable map regardless of the running
// gametype, and every stock MP map ships exactly three (verified across 13 retail zones).
// script_label is the authoritative "_a"/"_b"/"_c" id.
surv_get_flag_origins()
{
    flags = [];

    foreach ( e in getentarray( "flag_primary", "targetname" ) )
        flags[ flags.size ] = e;

    out = [];

    foreach ( e in flags )
    {
        if ( !isdefined( e.script_label ) )
            continue;

        // Preserve the authored point here. surv_make_vendor() needs it to detect when a
        // non-Domination map script has left a car/prop over the flag and our trace hit its roof.
        out[ e.script_label ] = e.origin;
    }

    // fallback: if the labels are missing, place by array order
    if ( !isdefined( out["_a"] ) && flags.size > 0 )
        out["_a"] = flags[0].origin;

    if ( !isdefined( out["_b"] ) && flags.size > 1 )
        out["_b"] = flags[1].origin;

    if ( !isdefined( out["_c"] ) && flags.size > 2 )
        out["_c"] = flags[2].origin;

    return out;
}

// -------------------------------------------------------------------------------------
// VENDOR PRESENTATION  --  a floating, slowly rotating, bobbing "laptop"
// -------------------------------------------------------------------------------------
// design: 24-36 units above ground, slow rotation, bobbing movement, glow, intermission
// only. The plinth stays put; the laptop is the part that floats and is hidden during a
// wave. prop_suitcase_bomb is the closest stock analogue to a field laptop/terminal.
surv_make_vendor( origin, type, title, world_icon, compass_icon )
{
    if ( !isdefined( origin ) )
        return;

    origin = surv_vendor_safe_origin( origin );

    v = spawnstruct();
    v.type   = type;
    v.title  = title;
    v.prompt = "Press ^3[{+activate}]^7 to open the ^3" + title;   // built once -> one configstring per station
    v.origin = origin;
    // Crate sits back on the flag origin exactly as it originally did. Only the LAPTOP keeps
    // the raised height (origin + 50), which is where it ended up with the +20 experiment.
    v.base   = origin;
    v.hover  = origin + ( 0, 0, 34 );      // lower (user, 09-11)

    // ⛔ no care-package crate under the station any more (user, 09-11). The plinth entity
    // still exists -- it carries the station's identity fields and the use logic -- it just
    // has no visible model; the Domination flag-base ring on the floor marks the spot.
    v.plinth = spawn( "script_model", v.base );
    v.plinth.angles = ( 0, 0, 0 );
    v.plinth setmodel( "tag_origin" );

    v.laptop = spawn( "script_model", v.hover );
    v.laptop.angles = ( 0, 0, 0 );
    v.laptop setmodel( "prop_suitcase_bomb" );

    // ⭐ THE USE TRIGGER LIVES ON THE PLINTH, NEVER ON THE LAPTOP.
    // makeusable() links the entity to the world, and a linked entity discards moveto() /
    // rotateyaw() -- which is exactly why the laptop sat dead still while its spin and bob
    // threads ran happily. Genuine T6 never moves a usable crate either: _supplydrop.gsc
    // carries one by linkto() (:2231) and drops it with physicslaunch, never by moveto.
    // Splitting the roles is also what the design asks for: "the plinth stays put; the
    // laptop is the part that floats".
    v.plinth.surv_type  = type;
    v.plinth.surv_title = title;
    // ⚠ the shop opens from the PLINTH but the mystery cache animates the LAPTOP. Without
    // this back-reference the cache spun the crate's model instead -- it turned the supply
    // crate into a rifle and then into a second suitcase.
    v.plinth.surv_laptop = v.laptop;

    v.world_icon = world_icon;
    v.compass_icon = compass_icon;
    v.objid   = getnextobjid();
    v.visible = 0;

    // World icon is separate from the compass objective icon. It is one level HUD element per
    // station (not per player), so restoring all three does not consume the per-player HUD cap.
    v.wp = newhudelem();
    v.wp.x = v.hover[0];
    v.wp.y = v.hover[1];
    v.wp.z = v.base[2] + 72;
    v.wp.archived = 1;
    v.wp.alpha = 0;
    v.wp setshader( world_icon, 7, 7 );
    v.wp setwaypoint( 0 );

    // Match stock dom.gsc: trace the floor normal and orient the ring to the surface. A plain
    // world-up spawn is what made the circle visibly float over sloped ground.
    surface = surv_vendor_surface( v.base );
    v.ring = surface.position;
    v.ring_forward = surface.forward;
    v.ring_right = surface.right;
    v.laptop thread surv_laptop_spin();
    v.laptop thread surv_laptop_bob( v.hover );

    level.surv_vendors[ level.surv_vendors.size ] = v;
}

// If another gametype's map script leaves a vehicle/prop over a Domination flag, a downward
// trace lands on its roof. Detect that raised surface (or blocked headroom) and move only this
// survival station to the nearest clear authored Path node. Nothing in the map is deleted.
surv_vendor_safe_origin( authored )
{
    grounded = surv_ground( authored );
    raised = grounded[2] > authored[2] + 12;
    clear = bullettracepassed( grounded + ( 0, 0, 8 ), grounded + ( 0, 0, 80 ), 0, undefined );

    if ( !raised && clear )
        return grounded;

    nodes = getnodesinradius( authored, 192, 0, 96, "Path", 16 );
    best = undefined;
    bestdist = 99999999;

    foreach ( node in nodes )
    {
        candidate = surv_ground( node.origin );

        if ( candidate[2] > authored[2] + 32 )
            continue;

        if ( !bullettracepassed( candidate + ( 0, 0, 8 ), candidate + ( 0, 0, 80 ), 0, undefined ) )
            continue;

        d = distancesquared( candidate, authored );

        if ( d < bestdist )
        {
            best = candidate;
            bestdist = d;
        }
    }

    if ( isdefined( best ) )
        return best;

    return grounded;
}

surv_vendor_surface( origin )
{
    surface = spawnstruct();
    trace = bullettrace( origin + ( 0, 0, 32 ), origin - ( 0, 0, 64 ), 0, undefined );
    upangles = vectortoangles( trace["normal"] );
    surface.position = trace["position"];
    surface.forward = anglestoforward( upangles );
    surface.right = anglestoright( upangles );
    return surface;
}

surv_laptop_spin()
{
    self endon( "death" );

    for ( ;; )
    {
        if ( isdefined( self.surv_cache_mode ) && self.surv_cache_mode )
        {
            // cache mode: spin up hard while the weapon models cycle
            self rotateyaw( 360, 0.5 );
            wait 0.5;
            continue;
        }

        self rotateyaw( 360, 6 );
        wait 6;
    }
}

surv_laptop_bob( base )
{
    self endon( "death" );

    for ( ;; )
    {
        self moveto( base + ( 0, 0, 5 ), 2 );
        wait 2;
        self moveto( base - ( 0, 0, 5 ), 2 );
        wait 2;
    }
}

// design: wave start removes all laptops, all vendor FX and all vendor waypoints.
surv_vendors_hide()
{
    if ( !isdefined( level.surv_vendors ) )
        return;

    foreach ( v in level.surv_vendors )
    {
        v surv_vendor_leave();

        // BOTH props go, not just the laptop. Hiding the laptop alone left the supply-drop
        // crate standing on the map for the whole wave, which is what "the carepackages
        // don't disappear" was.
        if ( isdefined( v.laptop ) )
            v.laptop hide();

        if ( isdefined( v.plinth ) )
        {
            v.plinth hide();
        }

        if ( isdefined( v.wp ) )
            v.wp.alpha = 0;

        v.visible = 0;

        if ( level.surv.enable_waypoints )
            objective_state( v.objid, "invisible" );
    }
}

// The stations make an entrance: the flag ring snaps on, the terminal rises into place
// out of the floor with a spark, and it sinks back on the way out.
surv_vendor_arrive()
{
    level endon( "game_ended" );

    if ( isdefined( level.surv.fx_ring ) )
    {
        self.ringfx = spawnfx( level.surv.fx_ring, self.ring, self.ring_forward, self.ring_right );
        triggerfx( self.ringfx );
    }

    playfx( level.surv.fx_zap, self.ring );
    playsoundatposition( level.surv.snd_buy, self.ring );

    if ( !isdefined( self.laptop ) )
        return;

    self.laptop.origin = self.hover - ( 0, 0, 40 );
    self.laptop moveto( self.hover, 0.8, 0.3, 0.3 );
}

surv_vendor_leave()
{
    if ( isdefined( self.ringfx ) )
    {
        self.ringfx delete();
        self.ringfx = undefined;
    }

    if ( !isdefined( self.laptop ) )
        return;

    playfx( level.surv.fx_zap, self.ring );
    self.laptop moveto( self.hover - ( 0, 0, 40 ), 0.6, 0.2, 0.2 );
    wait 0.65;
}

surv_vendors_show()
{
    if ( !isdefined( level.surv_vendors ) )
        return;

    foreach ( v in level.surv_vendors )
    {
        // A cursed mystery-cache roll disables only the buy phase in which it appears.
        // Every new vendor arrival clears that temporary lock.
        v.surv_disabled = 0;

        if ( isdefined( v.laptop ) )
            v.laptop show();

        if ( !isdefined( v.plinth ) )
            continue;

        v.plinth show();
        v thread surv_vendor_arrive();
        // ⛔ NO sethintstring. It takes a LOCALIZED reference (&"..."); every genuine call
        // site passes one, and we cannot add our own localized entries without rebuilding
        // en_patch_loc. The only reusable stock string was "capture crate", which read as
        // placeholder text on a shop. The waypoint icon plus the proximity prompt in
        // surv_vendor_prompt() carry the affordance instead.
        v.visible = 1;

        if ( isdefined( v.wp ) )
            v.wp.alpha = 0.85;

        // Objective waypoints give through-walls visibility, an on-screen distance
        // readout and a compass/minimap marker for free -- the same system the Domination
        // flags themselves use. That is exactly the design's "use stock objective marker
        // systems" requirement, so we do not hand-roll a HUD marker.
        if ( level.surv.enable_waypoints )
        {
            // The objective supplies only the clean compass/minimap navigation marker.
            if ( level.surv.vendor_objective )
            {
                objective_add( v.objid, "active", v.hover );
                objective_icon( v.objid, v.compass_icon );
            }
        }
    }
}

surv_disable_armory_for_buy()
{
    if ( level.surv.phase != "intermission" || !isdefined( level.surv_vendors ) )
        return;

    foreach ( v in level.surv_vendors )
    {
        if ( !isdefined( v ) || v.type != "armory" )
            continue;

        v.surv_disabled = 1;
        v.visible = 0;

        if ( isdefined( v.ringfx ) )
        {
            v.ringfx delete();
            v.ringfx = undefined;
        }

        if ( isdefined( v.laptop ) )
            v.laptop hide();

        if ( isdefined( v.plinth ) )
            v.plinth hide();

        if ( isdefined( v.wp ) )
            v.wp.alpha = 0;

        if ( level.surv.enable_waypoints )
            objective_state( v.objid, "invisible" );
    }
}

// Replaces the removed hint string. Shows a clean prompt only while you are actually stood
// at an open station. The text is a BOUNDED set (one per station, built once in
// surv_make_vendor), so it costs three configstrings for the whole match -- see the
// configstring note in surv_core::surv_update_hud().
surv_vendor_prompt()
{
    self endon( "disconnect" );
    level endon( "game_ended" );
    level endon( "surv_end_presentation" );

    shown = undefined;

    for ( ;; )
    {
        // 0.05 s: this loop also reads the USE press that opens a station
        wait 0.05;

        if ( !isdefined( self.surv_hud_prompt ) )
            continue;

        self.surv_near_revive = 0;

        // while shopping, the prompt + its backdrop ARE the menu footer + selection bar
        if ( isdefined( self.surv_shopping ) && self.surv_shopping )
        {
            shown = undefined;
            continue;
        }

        if ( isdefined( self.surv_drinking_perk ) && self.surv_drinking_perk )
        {
            self.surv_hud_prompt.alpha = 0;
            shown = undefined;
            continue;
        }

        near = undefined;

        // A downed squadmate's terminal always takes priority over the music-secret radio.
        rev = undefined;

        foreach ( p in level.players )
        {
            if ( !isdefined( p ) || !isplayer( p ) || p == self || !isdefined( p.surv_rev_ent ) )
                continue;

            if ( !isdefined( p.surv_down ) || !p.surv_down )
                continue;

            if ( distance( self.origin, p.surv_rev_ent.origin ) < 96 )
            {
                rev = p.surv_rev_ent;
                break;
            }
        }

        if ( isdefined( rev ) && isalive( self ) )
        {
            self.surv_near_revive = 1;

            if ( !isdefined( shown ) || shown != "rev" )
            {
                self.surv_hud_prompt settext( "Hold ^3[{+activate}]^7 to revive your squadmate" );
                shown = "rev";
            }

            self.surv_hud_prompt.alpha = 1;

            // Runtime makeusable triggers are inactive on this mode. The custom prompt is
            // already the authoritative range/input check, so pass its USE event into the
            // stock use-object listener. _gameobjects still owns the defuse weapon, animation,
            // hold cancellation, objective progress bar and completion callbacks.
            if ( self usebuttonpressed() && isdefined( rev.surv_rev_obj ) )
            {
                obj = rev.surv_rev_obj;

                if ( !isdefined( obj.inuse ) || !obj.inuse )
                    obj.trigger notify( "trigger", self );

                while ( self usebuttonpressed() )
                    wait 0.05;
            }

            continue;
        }

        if ( level.surv.phase == "combat" && isdefined( level.surv.wave_radio )
             && !level.surv.wave_radio.surv_radio_used
             && distance( self.origin, level.surv.wave_radio.origin ) < 96 )
            near = level.surv.wave_radio;

        if ( level.surv.phase == "intermission" )
        {
            // Extraction has priority over overlapping shops/PAP at the authored S&D pickup.
            if ( isdefined( level.surv.exfil_terminal ) && level.surv.exfil_terminal.active
                 && distance( self.origin, level.surv.exfil_terminal.origin ) < level.surv.exfil_radius )
                near = level.surv.exfil_terminal;

            // Pack-a-Punch first -- it is only ever on the map during a buy phase
            if ( !isdefined( near ) && isdefined( level.surv.pap ) && level.surv.pap.visible
                 && distance( self.origin, level.surv.pap.origin ) < 120 )
                near = level.surv.pap;

            if ( !isdefined( near ) && isdefined( level.surv_vendors ) )
            {
                foreach ( v in level.surv_vendors )
                {
                    if ( !isdefined( v.plinth ) || !v.visible
                         || ( isdefined( v.surv_disabled ) && v.surv_disabled ) )
                        continue;

                    if ( distance( self.origin, v.origin ) < 110 )
                    {
                        near = v;
                        break;
                    }
                }
            }
        }

        busy = ( isdefined( self.surv_shopping ) && self.surv_shopping );
        self.surv_near_station = isdefined( near );

        if ( isdefined( near ) && !busy && isalive( self ) )
        {
            prompt = near.prompt;

            if ( near.type == "exfil" && isdefined( self.surv_exfil_vote )
                 && self.surv_exfil_vote == near.id )
                prompt = near.voted_prompt;

            if ( !isdefined( shown ) || shown != prompt )
            {
                self.surv_hud_prompt settext( prompt );
                shown = prompt;
            }

            self.surv_hud_prompt.alpha = 1;

            // Stations are NOT makeusable(): a usable entity draws the engine's own
            // "Hold [Y]" hint on top of this one, half-drawn, and nothing can hide it.
            if ( self usebuttonpressed() )
            {
                self.surv_hud_prompt.alpha = 0;

                if ( near.type == "wave_radio" )
                    self surv_use_wave_radio( near );
                else if ( near.type == "pap" )
                    self thread surv_pack_a_punch( near );
                else if ( near.type == "exfil" )
                    level thread surv_exfil_vote( self, near );
                else
                    self thread surv_open_shop( near.type, near.title, near.laptop, near );

                while ( self usebuttonpressed() )
                    wait 0.05;
            }
        }
        else
        {
            self.surv_hud_prompt.alpha = 0;
            shown = undefined;
        }
    }
}

// -------------------------------------------------------------------------------------
// CATALOGS
// -------------------------------------------------------------------------------------
// design: the Armory sells no weapons directly -- only the Mystery Cache, ammo and
// attachments. Weapons come from the cache or from the ground.
surv_build_catalogs()
{
    c = spawnstruct();

    // ⛔ NEVER append to an array received as a PARAMETER. `arr[arr.size] = x` inside a
    // helper writes to a local, and when the caller passed a struct field there is no lvalue
    // to write back through. Build a plain local array and assign it once -- the form every
    // genuine script uses.
    a = [];
    a[a.size] = surv_item( "ammo",   "AMMO REFILL",              250 );
    a[a.size] = surv_item( "randatt", "RANDOM ATTACHMENT",       500 );
    a[a.size] = surv_item( "cache",  "MYSTERY CACHE",            950 );
    a[a.size] = surv_item( "autoturret_mp", "SENTRY GUN",        2000 );
    a[a.size] = surv_item( "gamble", "GAMBLER - ONCE PER WAVE", 1000 );
    c.armory = a;

    // ⚠ no "%" in any display string: settext treats it as a format specifier.
    a = [];
    a[a.size] = surv_item( "armor1", "ARMOR I   -25 PCT DMG",    750 );
    a[a.size] = surv_item( "armor2", "ARMOR II  -40 PCT DMG",   1500 );
    a[a.size] = surv_item( "armor3", "ARMOR III -50 PCT DMG",   2500 );
    a[a.size] = surv_item( "c4",     "C4",                        300 );
    a[a.size] = surv_item( "semtex", "SEMTEX",                   350 );
    c.supplies = a;

    // PERK VENDOR: five persistent-until-downed survival perks. Sentry moved to ARMORY.
    a = [];
    a[a.size] = surv_item( "perk_juggernog", "JUGGERNOG", 2500 );
    a[a.size] = surv_item( "perk_speedcola", "SPEED COLA", 3000 );
    a[a.size] = surv_item( "perk_staminup", "STAMIN-UP", 2000 );
    a[a.size] = surv_item( "perk_quickrevive", "QUICK REVIVE", 1500 );
    a[a.size] = surv_item( "perk_doubletap", "DOUBLE TAP", 2000 );
    c.perks = a;

    a = [];
    a[a.size] = surv_item( "pro_juggernog", "JUGGERNOG+", 2500 );
    a[a.size] = surv_item( "pro_speedcola", "SPEED COLA+", 3000 );
    a[a.size] = surv_item( "pro_staminup", "STAMIN-UP+", 2000 );
    a[a.size] = surv_item( "pro_quickrevive", "QUICK REVIVE+", 3000 );
    a[a.size] = surv_item( "pro_doubletap", "DOUBLE TAP+", 2000 );
    c.pro_perks = a;

    // ---- MYSTERY CACHE POOLS  (common 60% / rare 30% / legendary 10%) ----------------
    // All Synergy-listed MP guns, plus rare pre-fitted Dual Wield pistol outcomes. No default
    // weapon, knife, ballistic knife or riot shield. Launchers/crossbow stay genuinely scarce.
    c.pool_common    = surv_pool( "tar21_mp type95_mp sig556_mp hk416_mp mp7_mp pdw57_mp vector_mp insas_mp qcw05_mp evoskorpion_mp 870mcs_mp saiga12_mp fiveseven_mp fnp45_mp beretta93r_mp judge_mp kard_mp" );
    c.pool_rare      = surv_pool( "sa58_mp scar_mp saritch_mp xm8_mp an94_mp peacekeeper_mp mk48_mp qbb95_mp lsat_mp hamr_mp svu_mp dsr50_mp ballista_mp as50_mp ksg_mp srm1216_mp kard_dw_mp fiveseven_dw_mp fnp45_dw_mp beretta93r_dw_mp judge_dw_mp" );
    c.pool_legendary = surv_pool( "smaw_mp fhj18_mp usrpg_mp crossbow_mp raygun_mark2_mp" );

    level.surv_cat = c;
}

surv_item( id, name, price )
{
    it = spawnstruct();
    it.id    = id;
    it.name  = name;
    it.price = price;
    return it;
}

// returns a fresh array -- does NOT take one to fill in
surv_pool( refs )
{
    out = [];

    foreach ( r in strtok( refs, " " ) )
        out[ out.size ] = r;

    return out;
}

surv_catalog_for( type )
{
    if ( type == "armory" )
        return level.surv_cat.armory;

    if ( type == "supplies" )
        return level.surv_cat.supplies;

    if ( isdefined( self.surv_pro_menu_unlocked ) && self.surv_pro_menu_unlocked )
        return level.surv_cat.pro_perks;

    return level.surv_cat.perks;
}

surv_radio_perk_label( id )
{
    if ( id == "perk_juggernog" )
        return "JUGGERNOG";

    if ( id == "perk_speedcola" )
        return "SPEED COLA";

    if ( id == "perk_staminup" )
        return "STAMIN-UP";

    if ( id == "perk_quickrevive" )
        return "QUICK REVIVE";

    if ( id == "perk_doubletap" )
        return "DOUBLE TAP";

    return "";
}

surv_radio_pro_label( id )
{
    if ( id == "pro_juggernog" )
        return "JUGGERNOG";

    if ( id == "pro_speedcola" )
        return "SPEED COLA";

    if ( id == "pro_staminup" )
        return "STAMIN-UP";

    if ( id == "pro_quickrevive" )
        return "QUICK REVIVE";

    if ( id == "pro_doubletap" )
        return "DOUBLE TAP";

    return "";
}

surv_item_price( item )
{
    if ( item.id == "perk_quickrevive" && surv_solo() )
        return 500;

    if ( item.id == "armor1" || item.id == "armor2" || item.id == "armor3" )
    {
        lvl = int( getsubstr( item.id, 5, 6 ) );

        if ( isdefined( self.surv_armor ) && self.surv_armor > 0 )
        {
            if ( self.surv_armor == lvl )
                return 400;

            if ( self.surv_armor < lvl )
                return item.price - level.surv_cat.supplies[self.surv_armor - 1].price;
        }
    }

    return item.price;
}

surv_item_name( item )
{
    if ( item.id != "armor1" && item.id != "armor2" && item.id != "armor3" )
        return item.name;

    lvl = int( getsubstr( item.id, 5, 6 ) );

    if ( !isdefined( self.surv_armor ) || self.surv_armor <= 0 )
        return item.name;

    if ( self.surv_armor == lvl )
        return "REFILL ARMOR " + lvl;

    if ( self.surv_armor < lvl )
        return "UPGRADE ARMOR " + lvl;

    return item.name;
}

surv_item_available( type, item, laptop )
{
    if ( type == "supplies" && ( item.id == "c4" || item.id == "semtex" ) )
    {
        ref = "satchel_charge_mp";

        if ( item.id == "semtex" )
            ref = "sticky_grenade_mp";

        return !self hasweapon( ref ) || self getweaponammoclip( ref ) < 1;
    }

    if ( type == "supplies" && ( item.id == "armor1" || item.id == "armor2" || item.id == "armor3" ) )
    {
        lvl = int( getsubstr( item.id, 5, 6 ) );

        if ( !isdefined( self.surv_armor ) || self.surv_armor <= 0 )
            return true;

        if ( lvl < self.surv_armor )
            return false;

        if ( lvl == self.surv_armor )
            return self.surv_plates < 75 * ( lvl + 1 );

        return true;
    }

    if ( type == "armory" && item.id == "randatt" )
    {
        w = self getcurrentweapon();

        if ( !isdefined( w ) || w == "none" || surv_is_melee_weapon( w ) )
        {
            if ( isdefined( self.surv_menu_weapon ) )
                w = self.surv_menu_weapon;
        }

        if ( !isdefined( w ) || w == "none" || surv_is_melee_weapon( w )
             || surv_is_radio_weapon( w ) || issubstr( w, "_dw_mp" ) )
            return false;

        return surv_attachments_for( strtok( w, "+" )[0] ).size > 0;
    }

    // Shops are per-player and can remain open together. Only the physical cache laptop
    // is exclusive while its shared world-model animation is running.
    if ( type == "armory" && item.id == "cache" )
    {
        if ( !isdefined( laptop ) )
            return false;

        return !isdefined( laptop.surv_cache_mode ) || !laptop.surv_cache_mode;
    }

    if ( type == "armory" && item.id == "gamble" )
    {
        if ( !isdefined( level.surv.wave ) )
            return false;

        return !isdefined( self.surv_gambler_wave ) || self.surv_gambler_wave != level.surv.wave;
    }

    if ( type != "perks" )
        return true;

    pro_label = surv_radio_pro_label( item.id );

    if ( pro_label != "" )
        return self surv_has_perk_label( pro_label ) && !self surv_has_pro_perk( pro_label );

    label = surv_radio_perk_label( item.id );

    if ( label == "" )
        return true;

    return !self surv_has_perk_label( label );
}

// -------------------------------------------------------------------------------------
// SHOP MENU  --  the design's five layers
// -------------------------------------------------------------------------------------
//   L1 background panel   L2 border   L3 title   L4 scrollable list   L5 footer
//
// Controls (Synergy_MP scheme): AIM = up, FIRE = down, USE = buy, MELEE or JUMP = exit. There is no crouch-button
// builtin, so crouch is read as a STANCE change via getstance(), and USE is accepted as an
// alternate select so the mode stays playable on any control scheme.
//
// The retail controller cfg binds DPAD_UP/DOWN to +actionslot 1/2. The MP corpus has no script
// caller for those two button builtins, but the Wii U MP RPL exports both PlayerCmd functions;
// using the action-slot calls is therefore the retail-safe way to add scorestreak-selection
// navigation. Raw buttonpressed("DPAD_*") is DEVONLY and cannot be used in a live match.

// Synergy_MP's proven AIM/FIRE scheme plus the retail scorestreak-selection action slots.
// AIM/FIRE are only honoured when the other is not held, so squeezing both does nothing.
surv_menu_up()
{
    return ( self adsbuttonpressed() && !self attackbuttonpressed() ) || self actionslotonebuttonpressed();
}

surv_menu_down()
{
    return ( self attackbuttonpressed() && !self adsbuttonpressed() ) || self actionslottwobuttonpressed();
}

surv_open_shop( type, title, laptop, plinth )
{
    self endon( "disconnect" );
    self endon( "death" );
    level endon( "game_ended" );
    level endon( "surv_end_presentation" );

    if ( isdefined( self.surv_drinking_perk ) && self.surv_drinking_perk )
        return;

    items = self surv_catalog_for( type );

    if ( type == "perks" && isdefined( self.surv_pro_menu_unlocked ) && self.surv_pro_menu_unlocked )
        title = "PRO PERKS";

    if ( !isdefined( items ) || items.size == 0 )
        return;

    self.surv_shopping = 1;

    // ⚠ the shop takes the gun out of your hands, so anything that modifies "your weapon"
    // must use the one you were holding when you opened the menu.
    held = self getcurrentweapon();

    if ( isdefined( held ) && held != "none" && !surv_is_melee_weapon( held ) )
        self.surv_menu_weapon = held;

    // freezecontrols() suppresses +actionslot polling, which is why the visible D-pad glyphs
    // did nothing. A zero movement scale holds the shopper at the station while leaving every
    // menu button query alive.
    // Taking the station out of the usable set is a SEPARATE fix and is kept: standing on a
    // makeusable entity keeps the engine's own "Hold [Y]" prompt on screen underneath the
    // menu, and there is no API to hide it.
    // FIRE and MELEE are menu buttons now -- stop them shooting / knifing while browsing.
    // (freezecontrols() is the wrong tool: see the note above, it kills the queries.)
    self disableweapons();
    self setmovespeedscale( 0 );
    self thread surv_shop_guard();

    rows_visible = 6;       // one extra persistent row; still one shared menu per player
    idle = 0;
    sel   = 0;
    top   = 0;
    up_was = 0;
    down_was = 0;
    up_repeat_at = 0;
    down_repeat_at = 0;
    hud   = self surv_menu_open( title );
    rows_visible = hud.rows.size;

    // The vendor is opened by holding USE, so USE is still down on the first iteration and
    // the select branch below would instantly buy row 0. Drain it first.
    while ( isalive( self ) && self usebuttonpressed() )
        wait 0.05;

    while ( isalive( self ) && level.surv.phase == "intermission"
            && !( type == "armory" && isdefined( plinth )
                  && isdefined( plinth.surv_disabled ) && plinth.surv_disabled ) )
    {
        // ---- scroll window follows the selection --------------------------------
        if ( sel < top )
            top = sel;

        if ( sel >= top + rows_visible )
            top = sel - rows_visible + 1;

        self surv_menu_draw( hud, items, sel, top, rows_visible, type, laptop );

        // ---- input --------------------------------------------------------------
        // idle failsafe (see above): 300 x 0.05 s = 15 s with no button at all
        if ( self usebuttonpressed() || self meleebuttonpressed() || self jumpbuttonpressed()
             || self attackbuttonpressed() || self adsbuttonpressed()
             || self actionslotonebuttonpressed() || self actionslottwobuttonpressed() )
            idle = 0;
        else
            idle++;

        if ( idle > 300 )
        {
            self iprintln( "^3Shop closed (no input)" );
            break;
        }

        // MELEE = back/exit, exactly as Synergy; JUMP kept as a second way out
        if ( self meleebuttonpressed() || self jumpbuttonpressed() )
        {
            while ( self meleebuttonpressed() )
                wait 0.05;

            break;
        }

        up_now = self surv_menu_up();
        down_now = self surv_menu_down();
        now = gettime();
        move_up = up_now && !down_now && ( !up_was || now >= up_repeat_at );
        move_down = down_now && !up_now && ( !down_was || now >= down_repeat_at );

        if ( move_up )
        {
            sel--;

            if ( sel < 0 )
                sel = items.size - 1;

            self playlocalsound( level.surv.snd_deny );
            if ( !up_was )
                up_repeat_at = now + 280;
            else
                up_repeat_at = now + 90;
        }
        else if ( move_down )
        {
            sel++;

            if ( sel >= items.size )
                sel = 0;

            self playlocalsound( level.surv.snd_deny );
            if ( !down_was )
                down_repeat_at = now + 280;
            else
                down_repeat_at = now + 90;
        }
        else
        {
            if ( self usebuttonpressed() )
            {
                bought = self surv_buy( type, items[sel], laptop );

                while ( self usebuttonpressed() )
                    wait 0.05;

                // Every completed purchase returns the player to the world. Besides keeping
                // the interaction quick, this prevents a held USE from buying a second row.
                if ( bought )
                    break;
            }
        }

        up_was = up_now;
        down_was = down_now;

        wait 0.05;
    }

    self surv_menu_close();
    self notify( "surv_shop_closed" );
    self setmovespeedscale( self surv_player_move_scale() );
    self enableweapons();

    // drain USE so the prompt thread does not instantly re-open the station we just left
    while ( isalive( self ) && self usebuttonpressed() )
        wait 0.05;

    self.surv_shopping = 0;
}

// ---- THE MENU: one set of elements per player, created once --------------------------------
// ⛔ HUD ELEMENT CAP (~21 per player): creating a fresh menu per open pushed rows and the
// footer past the cap. The menu owns bg + border + title + rows; the footer and the selection
// bar are BORROWED from the station prompt, which is hidden whenever the menu is open.
// ⛔ CONFIGSTRING LAW: each row is ONE constant string per item ("NAME   $price").
surv_menu_create( rows_visible )
{
    h = spawnstruct();
    panel_h = 60 + rows_visible * 24;

    h.border = self createicon( "white", 428, panel_h + 8 );
    h.border setpoint( "CENTER", "CENTER", 0, 0 );
    h.border.color = ( 0.6, 0.75, 1 );
    h.border.sort  = 0;
    h.border.alpha = 0;

    h.bg = self createicon( "black", 420, panel_h );
    h.bg setpoint( "CENTER", "CENTER", 0, 0 );
    h.bg.sort  = 1;
    h.bg.alpha = 0;

    h.title = self createfontstring( "objective", 1.7 );
    h.title setpoint( "CENTER", "CENTER", 0, -30 - rows_visible * 12 );
    h.title.color = ( 1, 0.85, 0.35 );
    h.title.sort  = 3;
    h.title.alpha = 0;

    h.rows = [];

    for ( i = 0; i < rows_visible; i++ )
    {
        r = self createfontstring( "default", 1.45 );
        r setpoint( "LEFT", "CENTER", -180, surv_menu_row_y( i, rows_visible ) );
        r.sort  = 3;
        r.alpha = 0;
        h.rows[i] = r;
    }

    return h;
}

surv_menu_open( title )
{
    h = self.surv_menu;
    rv = h.rows.size;

    h.title setpoint( "CENTER", "CENTER", 0, -30 - rv * 12 );
    h.title settext( title );
    h.title.alpha  = 1;
    h.bg.alpha     = 0.78;
    h.border.alpha = 0.30;

    for ( i = 0; i < rv; i++ )
        h.rows[i].alpha = 1;

    // borrowed: prompt -> footer
    f = self.surv_hud_prompt;
    f setpoint( "CENTER", "CENTER", 0, 20 + rv * 12 );
    f.color = ( 0.75, 0.75, 0.75 );
    f.sort  = 3;
    f settext( "[{+speed_throw}]/[{+actionslot 1}] Up   [{+attack}]/[{+actionslot 2}] Down   [{+activate}] Buy   [{+melee}] Exit" );
    f.alpha = 1;

    // borrowed: prompt backdrop -> selection bar
    b = self.surv_hud_prompt_bg;
    b setshader( "white", 404, 22 );
    b setpoint( "CENTER", "CENTER", 0, surv_menu_row_y( 0, rv ) );
    b.color = ( 1, 0.85, 0.35 );
    b.sort  = 2;
    b.alpha = 0.16;

    return h;
}

surv_menu_close()
{
    h = self.surv_menu;
    h.title.alpha  = 0;
    h.bg.alpha     = 0;
    h.border.alpha = 0;

    for ( i = 0; i < h.rows.size; i++ )
        h.rows[i].alpha = 0;

    // hand the borrowed elements back exactly as surv_init_hud made them
    f = self.surv_hud_prompt;
    f.alpha = 0;
    f setpoint( "BOTTOM", "BOTTOM", 0, -84 );
    f.color = ( 1, 1, 1 );
    f.sort  = 2;

    b = self.surv_hud_prompt_bg;
    b.alpha = 0;
    b setshader( "black", 360, 26 );
    b setpoint( "BOTTOM", "BOTTOM", 0, -80 );
    b.color = ( 1, 1, 1 );
    b.sort  = 1;

}

surv_menu_draw( h, items, sel, top, rows_visible, type, laptop )
{
    for ( i = 0; i < rows_visible; i++ )
    {
        idx = top + i;

        if ( idx >= items.size )
        {
            h.rows[i] settext( "" );
            continue;
        }

        it        = items[idx];
        price     = self surv_item_price( it );
        available = self surv_item_available( type, it, laptop );
        afford    = ( available && isdefined( self.money ) && self.money >= price );

        h.rows[i] settext( self surv_item_name( it ) + "   $" + price );

        if ( idx == sel )
        {
            self.surv_hud_prompt_bg.y = surv_menu_row_y( i, rows_visible );

            if ( !available )
                h.rows[i].color = ( 0.35, 0.35, 0.35 );
            else if ( afford )
                h.rows[i].color = ( 1, 1, 1 );
            else
                h.rows[i].color = ( 1, 0.45, 0.4 );
        }
        else if ( !available )
            h.rows[i].color = ( 0.35, 0.35, 0.35 );
        else if ( afford )
            h.rows[i].color = ( 0.6, 0.85, 0.6 );
        else
            h.rows[i].color = ( 0.55, 0.4, 0.4 );
    }
}

surv_menu_row_y( i, rows_visible )
{
    return -8 - rows_visible * 12 + 24 + i * 24;
}

// -------------------------------------------------------------------------------------
// PURCHASE
// -------------------------------------------------------------------------------------
surv_buy( type, item, laptop )
{
    price = self surv_item_price( item );

    if ( !self surv_item_available( type, item, laptop ) )
    {
        self playlocalsound( level.surv.snd_unavailable );

        if ( type == "armory" && item.id == "cache" )
            self iprintln( "^1The cache is already spinning" );
        else if ( type == "armory" && item.id == "gamble" )
            self iprintln( "^1Gambler can only be used once per wave" );
        else if ( type == "armory" && item.id == "randatt" )
            self iprintln( "^1That weapon has no available attachments" );
        else if ( type == "supplies" && ( item.id == "c4" || item.id == "semtex" ) )
            self iprintln( "^1You already carry that grenade" );
        else
            self iprintln( "^1You already own that perk" );

        return false;
    }

    if ( !isdefined( self.money ) || self.money < price )
    {
        self playlocalsound( level.surv.snd_deny );
        self iprintln( "^1Not enough money" );
        return false;
    }

    ok = false;

    if ( type == "armory" )
        ok = self surv_buy_armory( item, laptop );
    else if ( type == "supplies" )
        ok = self surv_buy_supplies( item );
    else
        ok = self surv_buy_radio( item );

    if ( !ok )
        return false;

    self surv_try_spend( price );
    self surv_purchase_sound( type, item, laptop );
    return true;
}

surv_purchase_sound( type, item, laptop )
{
    // Gambler resolves after the menu closes; its cash-register cue belongs to the awarded
    // value, not to the stake leaving the player's balance.
    if ( item.id == "gamble" )
        return;

    self playlocalsound( level.surv.snd_buy );

    if ( type == "perks" )
    {
        label = surv_radio_perk_label( item.id );
        if ( label == "" )
            label = surv_radio_pro_label( item.id );
        if ( label != "" )
        {
            self.surv_drinking_perk = 1;
            self thread surv_drink_perk( label, laptop );
        }
    }
    else if ( type == "armory" && item.id == "randatt" )
        self playlocalsound( level.surv.snd_attachment );
}

surv_drink_perk( label, vendor )
{
    self endon( "disconnect" );
    // Do NOT endon death/game_ended: those exits must remove the temporary weapon and lock.
    // Polling also handles death in the menu, where shop_guard clears surv_shopping without
    // sending surv_shop_closed. A notification-only wait could strand this player forever.
    while ( isdefined( self.surv_shopping ) && self.surv_shopping
            && isalive( self ) && !level.surv.game_over )
        wait 0.05;

    w = "zombie_perk_bottle_revive_mp";
    gun = self getcurrentweapon();
    if ( self surv_drink_ok() )
    {
        self giveweapon( w );
        // The jingle belongs to the successful purchase, even if the bottle cannot be given.
        // Preserve the original bank's spatial mix and vendor distance falloff.
        switch ( label )
        {
            case "QUICK REVIVE": alias = "ub_perk_revive_sting"; break;
            case "SPEED COLA": alias = "ub_perk_speed_sting"; break;
            case "STAMIN-UP": alias = "ub_perk_stamin_sting"; break;
            case "JUGGERNOG": alias = "ub_perk_jugganog_sting"; break;
            case "DOUBLE TAP": alias = "ub_perk_doubletap_sting"; break;
        }
        vendor playsoundtoplayer( alias, self );
        // Match V4's native weapon-driven drink animation; do not manually play xanim.
        wait 0.1;
        if ( self hasweapon( w ) && self surv_drink_ok() )
        {
            self switchtoweapon( w );
            wait 0.25;
            for ( t = 0; t < 80 && self surv_drink_ok(); t++ )
                wait 0.05;
        }
    }

    self takeweapon( w );
    if ( self surv_drink_ok() && gun != "none" && self hasweapon( gun ) )
        self switchtoweapon( gun );
    self.surv_drinking_perk = 0;
}

surv_drink_ok()
{
    return isalive( self ) && !level.surv.game_over
           && !( isdefined( self.surv_down ) && self.surv_down );
}

surv_buy_armory( item, laptop )
{
    if ( item.id == "autoturret_mp" )
        return self surv_buy_radio( item );

    if ( item.id == "cache" )
    {
        // Atomic reservation: set the shared flag before returning to the scheduler, so two
        // players pressing USE on the same frame cannot both start a roll.
        if ( !isdefined( laptop ) || ( isdefined( laptop.surv_cache_mode ) && laptop.surv_cache_mode ) )
            return false;

        laptop.surv_cache_mode = 1;
        prize = self surv_roll_weapon();
        laptop thread surv_mystery_cache( self, prize );
        return true;
    }

    if ( item.id == "randatt" )
        return self surv_buy_attachment();

    if ( item.id == "gamble" )
    {
        // This field belongs to the player, not level, so each human gets one independent
        // attempt per wave. Reserve it before the deferred result to block double-use.
        self.surv_gambler_wave = level.surv.wave;
        self thread surv_gambler_resolve();
        return true;
    }

    if ( item.id == "ammo" )
    {
        foreach ( w in self getweaponslistprimaries() )
            self givemaxammo( w );

        self iprintln( "^2Ammo replenished" );
        return true;
    }

    // ---- attachments ------------------------------------------------------------
    // T6 has no builtin that bolts an attachment onto a held weapon: calcweaponoptions()
    // derives the packed option word from CREATE-A-CLASS data, which survival disables.
    // What the game DOES ship is a separate weapon asset per attachment variant
    // (sf_* suppressed, dualoptic_*, gl_* launcher), so an "attachment" here is a swap of
    // the held weapon for its variant. Same end result, no class data required.
    held = self getcurrentweapon();
    variant = surv_variant_of( held, item.id );

    if ( !isdefined( variant ) )
    {
        self iprintln( "^1That attachment does not fit this weapon" );
        return false;
    }

    self takeweapon( held );
    self giveweapon( variant );
    self givemaxammo( variant );
    self switchtoweapon( variant );
    self.surv_weapon = variant;
    self surv_remember_radio_loadout();
    self iprintln( "^2Fitted: " + item.name );
    return true;
}

// GAMBLER costs $1000 and is available once per player per wave. It is cash-only:
// 45% pays $0-$750, 35% pays $751-$1500, 15% pays $1501-$3000, and the rarest
// 5% pays $3001-$5000. It never modifies weapons, attachments, ammo or equipment.
surv_gambler_resolve()
{
    self endon( "disconnect" );
    self endon( "death" );
    self waittill( "surv_shop_closed" );

    // Keep the reveal out of the menu so a successful purchase still auto-closes it.
    for ( i = 0; i < 40; i++ )
    {
        if ( !( isdefined( self.surv_shopping ) && self.surv_shopping ) )
            break;

        wait 0.05;
    }

    wait 0.1;

    // A short accelerating/decelerating stock UI sequence makes the wager feel resolved
    // rather than silently replacing the balance. No HUD element or running configstring.
    for ( i = 0; i < 7; i++ )
    {
        self playlocalsound( level.surv.snd_countdown );
        wait 0.08 + i * 0.035;
    }

    self playlocalsound( level.surv.snd_gamble );

    if ( !isalive( self ) )
        return;

    roll = randomint( 100 );

    if ( roll < 45 )
        amount = randomintrange( 0, 751 );
    else if ( roll < 80 )
        amount = randomintrange( 751, 1501 );
    else if ( roll < 95 )
        amount = randomintrange( 1501, 3001 );
    else
        amount = randomintrange( 3001, 5001 );

    if ( amount <= 0 )
    {
        self playlocalsound( level.surv.snd_wager_loss );
        self iprintlnbold( "^1GAMBLER: THE HOUSE WINS" );
        return;
    }

    self surv_give_money( amount );
    self playlocalsound( level.surv.snd_buy );

    if ( amount <= 1500 )
        self playlocalsound( level.surv.snd_moveup );
    else
        self playlocalsound( level.surv.snd_wager_win );

    if ( amount == 5000 )
        self playlocalsound( level.surv.snd_promotion );

    self iprintlnbold( "^2GAMBLER WON ^3$" + amount );
}

// Map a base weapon to its variant, if that variant ships on this build. The lists are the
// exact sets found in the zone -- not every weapon has every variant.
surv_variant_of( held, kind )
{
    if ( !isdefined( held ) || held == "none" )
        return undefined;

    // already a variant: strip nothing, just refuse (no stacking)
    if ( surv_starts_with( held, "sf_" ) || surv_starts_with( held, "gl_" )
         || surv_starts_with( held, "dualoptic_" ) )
        return undefined;

    if ( kind == "supp" )
        set = "an94 evoskorpion hk416 insas mp7 pdw57 qcw05 sa58 saritch scar sig556 tar21 type95 vector";
    else if ( kind == "optic" )
        set = "an94 hamr hk416 lsat mk48 qbb95 sa58 saritch scar sig556 tar21 type95 xm8";
    else
        set = "an94 hk416 sa58 saritch scar sig556 tar21 type95 xm8";

    prefix = "sf_";

    if ( kind == "optic" )
        prefix = "dualoptic_";
    else if ( kind == "gl" )
        prefix = "gl_";

    foreach ( base in strtok( set, " " ) )
    {
        if ( held == base + "_mp" )
            return prefix + base + "_mp";
    }

    return undefined;
}

surv_starts_with( s, pre )
{
    return getsubstr( s, 0, pre.size ) == pre;
}

// Stock _class gives lethal quantities with setweaponammoclip(), not givemaxammo(). Accumulate
// purchases in that clip count up to the Survival cap. BO2 exposes only one lethal type at a
// time, so selecting the other type still swaps the lethal slot, but repeated purchases now
// create a real usable stack rather than resetting it to the weapon asset's default of one.
surv_add_grenade( ref, amount )
{
    count = 0;

    if ( self hasweapon( ref ) )
        count = self getweaponammoclip( ref );

    count += amount;

    if ( count > level.surv.grenade_stack_max )
        count = level.surv.grenade_stack_max;

    self giveweapon( ref );
    self setweaponammoclip( ref, count );
    return count;
}

surv_buy_supplies( item )
{
    if ( item.id == "armor1" || item.id == "armor2" || item.id == "armor3" )
    {
        lvl = 1;

        if ( item.id == "armor2" )
            lvl = 2;

        if ( item.id == "armor3" )
            lvl = 3;

        if ( isdefined( self.surv_armor ) && self.surv_armor > lvl )
        {
            self iprintln( "^1You already own stronger armor" );
            return false;
        }

        if ( isdefined( self.surv_armor ) && self.surv_armor == lvl )
        {
            if ( self.surv_plates >= 75 * ( lvl + 1 ) )
            {
                self iprintln( "^1Armor is already intact" );
                return false;
            }

            self.surv_plates = 75 * ( lvl + 1 );
            self surv_update_hud();
            self iprintln( "^2Armor refilled" );
            return true;
        }

        self.surv_armor  = lvl;
        self.surv_plates = 75 * ( lvl + 1 );
        self surv_update_hud();
        self iprintln( "^2Armor " + lvl + " equipped" );
        return true;
    }

    if ( item.id == "c4" )
        ref = "satchel_charge_mp";
    else if ( item.id == "semtex" )
        ref = "sticky_grenade_mp";
    else
        return false;

    if ( self hasweapon( ref ) && self getweaponammoclip( ref ) >= level.surv.grenade_stack_max )
    {
        self iprintln( "^1That grenade stack is full" );
        return false;
    }

    count = self surv_add_grenade( ref, 1 );
    self iprintln( "^2Purchased " + item.name + " ^7x" + count );
    return true;
}

// item.id is the registerkillstreak() TYPE string. Verified against _killstreaks.gsc:88 --
// registerkillstreak( killstreaktype, killstreakweapon, menuname, ... ) -- so on T6 the type
// IS the "_mp" name: radar_mp is the UAV, supply_drop_mp the care package, and so on. (MW2's
// short names like "uav" are a different engine's convention and do not resolve here.) Our
// catalog ids were already correct, so a wrong id was NOT the reason nothing arrived.
//
// The real problem is that givekillstreak() returns NOTHING and fails SILENTLY on three
// early-outs inside givekillstreakinternal() (_killstreaks.gsc:423):
//     level.gameended · !iskillstreaksenabled() · !isdefined( level.killstreaks[type] )
// The player was charged and got nothing, with no way to tell which gate closed.
surv_buy_radio( item )
{
    pro_label = surv_radio_pro_label( item.id );

    if ( pro_label != "" )
        return self surv_grant_pro_perk( pro_label );

    label = surv_radio_perk_label( item.id );

    if ( label != "" )
        return self surv_grant_perk( label );

    if ( item.id != "autoturret_mp" )
    {
        self iprintln( "^1That vendor item is unavailable" );
        return false;
    }

    // ⭐ Synergy_MP's method: hand the killstreak WEAPON over directly. The old path went
    // through givekillstreak() + a level.killstreaks[id] lookup keyed on names that are not
    // killstreak weapons, and gated on level.killstreaksenabled.
    // isinventory = 1, exactly as Synergy calls it.
    // ⛔ NOT here: the shop holds disableweapons() + movement scale 0 while the menu is up,
    // and a killstreak issued into that state never reaches the player's hands. Wait for the
    // menu to close, then issue it -- and refund if the engine still refuses.
    self thread surv_issue_killstreak( item );
    self iprintln( "^2" + item.name + " will deploy as you close the menu" );
    return true;
}

surv_issue_killstreak( item )
{
    self endon( "disconnect" );
    self endon( "death" );

    self waittill( "surv_shop_closed" );

    // ⚠ the shop holds movement scale 0 + disableweapons, and both are released AFTER the
    // notify. Wait for the shop state to actually clear, then give it another beat before
    // handing over a killstreak -- issuing into a half-restored state was a suspect.
    for ( i = 0; i < 40; i++ )
    {
        if ( !( isdefined( self.surv_shopping ) && self.surv_shopping ) )
            break;

        wait 0.05;
    }

    wait 1.5;

    if ( !isalive( self ) )
        return;

    // ⛔ THE WEAPON ALONE IS NOT ENOUGH. killstreakwaiter() resolves what to fire from the
    // killstreak the player OWNS (gettopkillstreak), not from the weapon in their hands, so a
    // bare weapon only ever worked for the HELD guns (Death Machine, Grim Reaper). Ask the
    // engine which killstreak this weapon belongs to and grant that.
    if ( !isdefined( level.maxinventoryscorestreaks ) )
        level.maxinventoryscorestreaks = 4;

    type = maps\mp\killstreaks\_killstreaks::getkillstreakforweapon( item.id );

    if ( isdefined( type ) )
        // ⛔ NEVER pass the 4th argument: givekillstreak( type, streak, suppress, noxp ) writes
        // noxp into pers["killstreak_has_been_used"], i.e. it hands the streak over already
        // marked USED, and the use path then refuses it. This was the bug.
        self maps\mp\killstreaks\_killstreaks::givekillstreak( type, 1 );
    else
        self maps\mp\killstreaks\_killstreaks::givekillstreakweapon( item.id, 1 );

    if ( !self hasweapon( item.id ) )
    {
        self iprintln( "^1" + item.name + " could not be issued. Refunded" );
        self surv_give_money( item.price );
        return;
    }

    // ⛔ NO switchtoweapon: Synergy hands the killstreak over and leaves it alone, which is
    // what puts it in the inventory slot instead of the player's hands.
    self iprintln( "^2" + item.name + " is in your inventory" );

    if ( isdefined( type ) )
    {
        self thread surv_ks_backstop( type, item.id );
        self.surv_ks_pending = type;
        self.surv_ks_pending_w = item.id;
        self thread surv_ks_deploy_watch();
        self iprintln( "Press ^3[{+actionslot 4}]^7 to deploy it" );
    }
}

// -------------------------------------------------------------------------------------
// MYSTERY CACHE
// -------------------------------------------------------------------------------------
// design: menu closes, the laptop enters cache mode, weapon models cycle rapidly for
// 3-4 s at 0.15-0.20 s per model, the weapon locks, and it REPLACES the currently held
// weapon (the other slot is untouched -- that is the risk).
surv_mystery_cache( player, prize )
{
    // No screen banner: the cycling world model communicates the roll, and the awarded gun
    // immediately appears in hand. This also avoids exposing internal weapon asset names.
    wait 0.1;

    if ( isdefined( player ) && isplayer( player ) )
        player playlocalsound( level.surv.snd_gamble );

    // ---- cycle the world models on the laptop --------------------------------------
    elapsed = 0;
    duration = 3.5;

    while ( elapsed < duration )
    {
        ref = surv_roll_weapon_display();
        model = getweaponmodel( ref );

        if ( isdefined( model ) && model != "" )
            self setmodel( model );

        step = 0.175;
        wait step;
        elapsed += step;
    }

    // ---- lock ------------------------------------------------------------------------
    cursed = ( prize == "surv_dog_toy" );
    prizemodel = undefined;

    if ( cursed )
    {
        if ( randomint( 2 ) )
            prizemodel = "german_shepherd_vest";
        else
            prizemodel = "german_shepherd_vest_black";
    }
    else
        prizemodel = getweaponmodel( prize );

    if ( isdefined( prizemodel ) && prizemodel != "" )
        self setmodel( prizemodel );

    if ( cursed )
        playsoundatposition( "aml_dog_bark_close", self.origin );

    wait 1.75;

    if ( cursed )
    {
        // A script_model can wear the dog model, but it cannot animate. Use an invisible
        // mover as the flight carrier and link a real dog actor to it. The actor receives
        // only the stock locomotion anim -- no patrol/hunt threads -- so this sight gag
        // cannot attack anybody or consume one of the live wave-dog count slots.
        toy = spawn( "script_model", self.origin );
        toy.angles = ( 0, randomint( 360 ), 0 );
        toy_actor = undefined;
        spawner = getent( "dog_spawner", "targetname" );

        if ( isdefined( spawner ) )
        {
            toy_actor = spawner spawnactor();

            if ( isdefined( toy_actor ) )
            {
                toy_actor forceteleport( toy.origin, toy.angles );
                toy_actor maps\mp\killstreaks\_dogs::init_dog();
                toy_actor.targetname = "surv_cursed_dog_toy";
                toy_actor.aiteam = "axis";
                toy_actor setmodel( prizemodel );
                toy_actor setcandamage( 0 );
                toy_actor linkto( toy );
                toy_actor thread surv_cursed_dog_anim_loop();
            }
        }

        // Safe visual fallback for a map whose stock dog spawner failed to initialise.
        if ( !isdefined( toy_actor ) )
            toy setmodel( prizemodel );

        fire_host = toy;

        if ( isdefined( toy_actor ) )
            fire_host = toy_actor;

        fire = surv_attach_fx( fire_host, level.surv.fx_fire_big, 16 );
        toy playloopsound( "veh_onfire_fire_loop" );
        toy playsound( "wpn_rocket_fire_chopper" );
        earthquake( 0.45, 1.5, toy.origin, 1000 );
        toy moveto( toy.origin + ( randomintrange( -220, 221 ), randomintrange( -220, 221 ), 2600 ), 3.0, 0.4, 0.4 );
        toy rotatevelocity( ( 420, 560, 320 ), 3.0 );

        if ( isdefined( player ) && isplayer( player ) )
        {
            player surv_give_money( 950 );
            player iprintlnbold( "^7THE DOG TOOK THE ARMORY  ^2+$950" );
        }

        surv_disable_armory_for_buy();
        surv_play_2d( level.surv.snd_wager_loss );
        wait 0.6;
        playsoundatposition( "aml_dog_growl", self.origin );
        wait 2.4;

        if ( isdefined( toy ) )
            toy stoploopsound( 0.2 );

        if ( isdefined( fire ) )
        {
            fire unlink();
            fire delete();
        }

        if ( isdefined( toy_actor ) )
        {
            toy_actor unlink();
            toy_actor delete();
        }

        if ( isdefined( toy ) )
            toy delete();

        self setmodel( "prop_suitcase_bomb" );
        self.surv_cache_mode = 0;
        return;
    }

    // ---- grant: FILL an empty slot first, only then replace ---------------------------
    // A player carrying one gun should end up with two; a player already carrying two
    // trades the one in their hands. getweaponslistprimaries() counts real guns only, so
    // the knife and the grenades bought from SUPPLIES do not make the player look "full".
    if ( isdefined( player ) && isplayer( player ) && isalive( player ) )
    {
        prim = player getweaponslistprimaries();
        count = 0;

        if ( isdefined( prim ) )
            count = prim.size;

        if ( count >= 2 )
        {
            held = player getcurrentweapon();

            if ( isdefined( held ) && held != "none" && held != "knife_mp" )
                player takeweapon( held );
        }

        player giveweapon( prize );
        player givemaxammo( prize );
        player switchtoweapon( prize );
        player.surv_weapon = prize;
        player surv_remember_radio_loadout();
        // A single stock cue avoids carrying a large per-weapon alias table in the Wii U
        // gametype, whose loose-script loader hard-caps this file at 128 KiB.
        player playlocalsound( "mpl_flag_pickup_plr" );
    }

    // This thread belongs to the laptop, so a buyer dying or disconnecting cannot leave the
    // shared cache permanently locked for everyone else.
    self setmodel( "prop_suitcase_bomb" );
    self.surv_cache_mode = 0;
}

// Stock dog_move::moveloop keeps the locomotion state alive at this cadence. Reusing
// that loop makes the airborne dog flail/run continuously without starting dog AI.
surv_cursed_dog_anim_loop()
{
    self endon( "death" );

    for ( ;; )
    {
        self setanimstate( "move_run" );
        wait 0.2;
    }
}

surv_roll_weapon_display()
{
    r = randomint( 100 );

    if ( r < 60 )
        pool = level.surv_cat.pool_common;
    else if ( r < 90 )
        pool = level.surv_cat.pool_rare;
    else
        pool = level.surv_cat.pool_legendary;

    return pool[ randomint( pool.size ) ];
}

// design weighting: common 60% / rare 30% / legendary 10%.
surv_roll_weapon()
{
    // Five-percent Treyarch-style dud: a flaming dog "toy" steals the Armory for the rest
    // of this buy phase, but the buyer gets the complete cache price back.
    if ( level.surv.wave >= 5 && randomint( 100 ) < 5 )
        return "surv_dog_toy";

    prize = level.surv_cat.pool_common[0];

    // At two carried primaries there are still 36 valid guns, so this bounded retry is
    // effectively guaranteed while remaining safe if inventory rules change later.
    for ( tries = 0; tries < 64; tries++ )
    {
        r = randomint( 100 );

        if ( r < 60 )
            pool = level.surv_cat.pool_common;
        else if ( r < 90 )
            pool = level.surv_cat.pool_rare;
        else
            pool = level.surv_cat.pool_legendary;

        prize = pool[ randomint( pool.size ) ];

        if ( !self surv_has_weapon_base( prize ) )
            return prize;
    }

    return prize;
}

surv_weapon_base( weapon )
{
    base = strtok( weapon, "+" )[0];
    if ( issubstr( base, "_dw_mp" ) )
        return strtok( base, "_" )[0] + "_mp";
    if ( base == "raygun_mark2_upgraded_mp" )
        return "raygun_mark2_mp";

    if ( surv_starts_with( base, "dualoptic_" ) )
        return getsubstr( base, 10, base.size );

    if ( surv_starts_with( base, "sf_" ) || surv_starts_with( base, "gl_" ) )
        return getsubstr( base, 3, base.size );

    return base;
}

surv_has_weapon_base( candidate )
{
    wanted = surv_weapon_base( candidate );
    weapons = self getweaponslistprimaries();

    if ( !isdefined( weapons ) )
        return false;

    foreach ( weapon in weapons )
    {
        if ( surv_weapon_base( weapon ) == wanted )
            return true;
    }

    return false;
}


// =====================================================================================
// FEATURE PASS 2
// =====================================================================================

// ---- SHOP GUARD -------------------------------------------------------------------------
// Runs alongside an open shop. If the player dies (the shop thread is endon("death") and
// would otherwise leave them immobile, weapon-less and flagged as shopping) this undoes it.
surv_shop_guard()
{
    self endon( "disconnect" );
    self endon( "surv_shop_closed" );
    level endon( "game_ended" );
    level endon( "surv_end_presentation" );

    self waittill( "death" );

    self setmovespeedscale( self surv_player_move_scale() );
    self enableweapons();
    self.surv_shopping = 0;
}

// ---- FOG -------------------------------------------------------------------------------
// setvolfog, 18 args, in the retail order (maps/mp/_art.gsc). Called at WAVE start and WAVE
// END only -- an 18-arg setvolfog from onstartgametype was one of the load-time crashes, so
// it must never run during level load. 17th argument = 0, as at every retail call site.
// ⚠ Maps that do not script fog themselves may ignore it; the HUD haze is the guaranteed layer.
// ---- LIGHTNING FLASH --------------------------------------------------------------------
// No HUD flash layer: the renderer sky/sun palette now supplies the storm flicker.
surv_lightning_flash()
{
    surv_electrify_dogs( level.surv.fx_elec );
}

surv_electrify_dogs( fx )
{
    foreach ( d in getentarray( "attack_dog", "targetname" ) )
    {
        if ( isdefined( d ) && isalive( d ) )
            playfx( fx, d.origin + ( 0, 0, 18 ) );
    }
}

// ---- STORM WAVE ------------------------------------------------------------------------
// Constant sparking dogs, frequent lightning, and now and then a bolt that kills a dog
// outright with an EMP burst -- the storm is dangerous to them too.
surv_storm_wave()
{
    level endon( "surv_wave_end" );
    level endon( "game_ended" );

    next_strike = gettime() + randomintrange( 7000, 12000 );

    while ( level.surv.phase == "combat" && !level.surv.game_over )
    {
        surv_electrify_dogs( level.surv.fx_zap );

        if ( gettime() >= next_strike )
        {
            next_strike = gettime() + randomintrange( 7000, 12000 );
            level thread surv_storm_strike();
        }

        wait 0.6;
    }
}

// A strike you can see coming: the target arcs for a second, then the bolt lands and jumps to
// every dog around it. ⚠ the sound is POSITIONED (playsoundatposition) so it falls off with
// distance -- the old 2D explosion on every strike is what drowned the wave out.
surv_storm_strike()
{
    level endon( "surv_wave_end" );
    level endon( "game_ended" );

    dogs = getentarray( "attack_dog", "targetname" );
    live = [];

    foreach ( d in dogs )
    {
        if ( isdefined( d ) && isalive( d ) )
            live[live.size] = d;
    }

    if ( live.size == 0 )
        return;

    tgt = live[ randomint( live.size ) ];
    pos = tgt.origin;

    // ---- the tell: one second of building charge on the target ----------------------
    for ( k = 0; k < 5; k++ )
    {
        if ( !isdefined( tgt ) || !isalive( tgt ) )
            return;

        pos = tgt.origin;
        playfx( level.surv.fx_zap, pos + ( 0, 0, 12 ) );
        playsoundatposition( level.surv.snd_thunder_far, pos );
        wait 0.2;
    }

    // ---- the bolt ---------------------------------------------------------------------
    playsoundatposition( level.surv.snd_thunder, pos );
    earthquake( 0.3, 0.8, pos, 700 );

    if ( isdefined( tgt ) && isalive( tgt ) )
        tgt dodamage( tgt.health + 50, pos );

    // ---- the chain: it jumps to every dog nearby --------------------------------------
    foreach ( d in live )
    {
        if ( !isdefined( d ) || !isalive( d ) )
            continue;

        if ( distance( d.origin, pos ) > 350 )
            continue;

        playfx( level.surv.fx_zap, d.origin + ( 0, 0, 12 ) );
        d dodamage( int( d.maxhealth * 0.5 ), pos );
    }

}

// ---- GROUND MIST ---------------------------------------------------------------------------
// setvolfog only works where a map scripts fog. This works everywhere: one-shot smoke-grenade
// clouds dropped on the ground around each player, never on top of them, so the fight is
// always wading through drifting cloud a few metres out.
surv_mist_wave()
{
    level endon( "surv_wave_end" );
    level endon( "game_ended" );

    while ( level.surv.phase == "combat" && !level.surv.game_over )
    {
        foreach ( p in level.players )
        {
            if ( !isdefined( p ) || !isplayer( p ) || p is_bot() || !isalive( p ) )
                continue;

            a = randomint( 360 );
            d = randomintrange( level.surv.mist_min, level.surv.mist_max );
            spot = p.origin + ( cos( a ) * d, sin( a ) * d, 0 );
            // ⛔ never read a trace key blind: an undefined read kills the thread silently,
            // which is exactly why no mist appeared. "position" is always present.
            tr = bullettrace( spot + ( 0, 0, 120 ), spot - ( 0, 0, 400 ), 0, undefined );
            playfx( level.surv.fx_mist, tr["position"] );
        }

        wait level.surv.mist_every;
    }
}

// ---- VOLATILE WAVE: the dog blows up where it died (idea 5) ------------------------------
// Retail-safe stand-in for "drop a live semtex": magicgrenade() is DEV-ONLY in the stock
// corpus, so the blast is built from radiusdamage + FX. A blinking red warning gives about a
// second to get clear. No attacker is passed, so it hurts players too -- that is the point --
// and it chains into other dogs.
// Stock Zombies attaches invisible script_models to the wolf's bones, then starts FX on
// their tag_origin. Use the imported stock eye/flame FX without ZM clientfields or AI logic.
surv_dog_visuals()
{
    // No death/game_ended endon: it would bypass deletion of the linked emitters.
    wait 0.1;

    if ( !isdefined( self ) || !isalive( self ) || level.surv.game_over )
        return;

    carriers = [];
    // Stock eye FX covers both eyes from the LEFT eye carrier; don't double it up.
    carriers[0] = self surv_dog_fx_carrier( "j_eyeball_le", level.surv.fx_dog_eye );
    electric = self.surv_storm;
    next_zap = gettime() + 1600;

    if ( electric )
        carriers[1] = self surv_dog_fx_carrier( "j_spine4", level.surv.fx_elec );
    else
        carriers[1] = self surv_dog_fx_carrier( "tag_origin", level.surv.fx_dog_fire );

    while ( isdefined( self ) && isalive( self ) && !level.surv.game_over
            && level.surv.phase == "combat" )
    {
        // Retail Shock Charge spawner lasts 1480 ms; restart only after it finishes.
        // Eye/fire FX loop indefinitely and must be started once, never every poll.
        if ( electric && gettime() >= next_zap && isdefined( carriers[1] ) )
        {
            playfxontag( level.surv.fx_elec, carriers[1], "tag_origin" );
            next_zap = gettime() + 1600;
        }
        wait 0.1;
    }

    foreach ( carrier in carriers )
    {
        if ( isdefined( carrier ) )
        {
            carrier unlink();
            carrier delete();
        }
    }
}

surv_dog_fx_carrier( bone, fx )
{
    carrier = spawn( "script_model", self gettagorigin( bone ) );
    carrier.angles = self gettagangles( bone );
    carrier setmodel( "tag_origin" );
    carrier.surv_fx = 1; // also covered by wave-boundary surv_fx_sweep()
    carrier linkto( self, bone );
    playfxontag( fx, carrier, "tag_origin" );
    return carrier;
}

surv_dog_blast( pos )
{
    level endon( "game_ended" );

    for ( i = 0; i < 3; i++ )
    {
        playfx( level.surv.fx_zap, pos + ( 0, 0, 8 ) );      // ⛔ fx_warn is a LOOP
        wait 0.35;
    }

    playfx( level.surv.fx_explode, pos );
    playsoundatposition( "wpn_grenade_explode", pos );      // as _supplydrop.gsc
    earthquake( 0.45, 0.8, pos, 600 );
    radiusdamage( pos + ( 0, 0, 16 ), 200, 110, 25 );
}

// ---- SITES: Headquarters (Pack-a-Punch) and Hardpoint zones -----------------------------
// Both are map entities every MP map ships for those modes, which is what makes the features
// map-independent -- the same reasoning as the Domination flags for the vendors. Their own
// visuals are hidden here; each feature shows only what it is using.
surv_init_sites()
{
    level.surv.hq_spots = [];
    level.surv.pap_cycle = [];
    level.surv.pap_cycle_pos = 0;
    level.surv.pap_cycle_count = 0;

    foreach ( r in getentarray( "hq_hardpoint", "targetname" ) )
    {
        level.surv.hq_spots[ level.surv.hq_spots.size ] = r.origin;
        surv_set_visuals( surv_visuals_of( r ), 0 );
    }

    level.surv.hp_zones = [];
    level.surv.hp_cycle = [];
    level.surv.hp_cycle_pos = 0;
    level.surv.hp_cycle_count = 0;
    trigs = getentarray( "koth_zone_trigger", "targetname" );

    foreach ( zc in getentarray( "koth_zone_center", "targetname" ) )
    {
        trig = undefined;

        foreach ( t in trigs )
        {
            if ( zc istouching( t ) )
            {
                trig = t;
                break;
            }
        }

        if ( !isdefined( trig ) )
            continue;

        z = spawnstruct();
        z.origin  = zc.origin;
        z.trig    = trig;

        // ⭐ THE OUTLINE, EXACTLY AS koth.csc READS IT: the zone centre and its edge markers
        // are map STRUCTS (getstructarray), not entities -- every getentarray probe found
        // nothing because there is nothing of that kind to find.
        z.markers = [];

        foreach ( c in getstructarray( "koth_zone_center", "targetname" ) )
        {
            if ( !isdefined( c.target ) || distance( c.origin, z.origin ) > 96 )
                continue;

            z.markers = getstructarray( c.target, "targetname" );
            break;
        }
        z.visuals = surv_visuals_of( zc );
        surv_set_visuals( z.visuals, 0 );
        level.surv.hp_zones[ level.surv.hp_zones.size ] = z;
    }

    // one objective id each, reused every time -- ids are a fixed pool and are never
    // handed back if you allocate per use
    level.surv.hp_objid  = getnextobjid();
    level.surv.pap_objid = getnextobjid();

    // One persistent global marker, reused at each landing rather than allocating per wave.
    level.surv.pap_wp = newhudelem();
    level.surv.pap_wp.archived = 1;
    level.surv.pap_wp.alpha = 0;
    level.surv.pap_wp setshader( "pack_hud_ub", 7, 7 );
    level.surv.pap_wp setwaypoint( 0 );

}

// the entity plus everything it targets -- exactly how hq.gsc / koth.gsc build "visuals"
surv_visuals_of( ent )
{
    v = [];
    v[0] = ent;

    if ( isdefined( ent.target ) )
    {
        foreach ( o in getentarray( ent.target, "targetname" ) )
            v[ v.size ] = o;
    }

    return v;
}

// show()/hide() as _gameobjects::setmodelvisibility does. Always left NON-solid: the zone
// outline must never block players or dogs.
surv_set_visuals( visuals, on )
{
    foreach ( e in visuals )
    {
        if ( !isdefined( e ) )
            continue;

        if ( on )
            e show();
        else
            e hide();

        if ( isdefined( e.classname ) && ( e.classname == "script_brushmodel" || e.classname == "script_model" ) )
            e notsolid();
    }
}

// Belt and braces: at every wave boundary, delete any fx carrier still in the world. An
// entity whose owner vanished without notifying has no other way home.
surv_fx_sweep()
{
    foreach ( e in getentarray( "script_model", "classname" ) )
    {
        if ( !isdefined( e ) || !isdefined( e.surv_fx ) )
            continue;

        e unlink();
        e delete();
    }
}

// A shuffled bag gives every authored location one visit before any location repeats.
// Each new bag is randomized and cannot start on the location that ended the prior bag.
surv_shuffled_indices( n, avoid_first )
{
    order = [];

    for ( i = 0; i < n; i++ )
        order[order.size] = i;

    for ( i = 0; i < n - 1; i++ )
    {
        j = i + randomint( n - i );
        swap = order[i];
        order[i] = order[j];
        order[j] = swap;
    }

    if ( n > 1 && order[0] == avoid_first )
    {
        swap = order[0];
        order[0] = order[1];
        order[1] = swap;
    }

    return order;
}

surv_next_pap_index( n )
{
    if ( level.surv.pap_cycle_count != n || level.surv.pap_cycle_pos >= level.surv.pap_cycle.size )
    {
        level.surv.pap_cycle = surv_shuffled_indices( n, level.surv.pap_last );
        level.surv.pap_cycle_pos = 0;
        level.surv.pap_cycle_count = n;
    }

    i = level.surv.pap_cycle[level.surv.pap_cycle_pos];
    level.surv.pap_cycle_pos++;
    level.surv.pap_last = i;
    return i;
}

surv_next_hp_index( n )
{
    if ( level.surv.hp_cycle_count != n || level.surv.hp_cycle_pos >= level.surv.hp_cycle.size )
    {
        level.surv.hp_cycle = surv_shuffled_indices( n, level.surv.hp_last );
        level.surv.hp_cycle_pos = 0;
        level.surv.hp_cycle_count = n;
    }

    i = level.surv.hp_cycle[level.surv.hp_cycle_pos];
    level.surv.hp_cycle_pos++;
    level.surv.hp_last = i;
    return i;
}

surv_pap_spot_clear( spot )
{
    if ( !isdefined( level.surv_vendors ) )
        return true;

    foreach ( v in level.surv_vendors )
    {
        if ( isdefined( v.origin ) && distance( spot, v.origin ) < level.surv.pap_vendor_clearance )
            return false;
    }

    return true;
}

// Prefer the authored HQ locations. If a map overlaps all of them with Domination flags,
// Hardpoint centres are the next map-authored, playable objective locations. Never invent an
// offset that could put the crate in geometry or outside the playable space.
surv_pap_safe_spots()
{
    spots = [];

    if ( isdefined( level.surv.hq_spots ) )
    {
        foreach ( spot in level.surv.hq_spots )
        {
            if ( surv_pap_spot_clear( spot ) )
                spots[spots.size] = spot;
        }
    }

    if ( spots.size > 0 )
        return spots;

    if ( isdefined( level.surv.hp_zones ) )
    {
        foreach ( zone in level.surv.hp_zones )
        {
            if ( isdefined( zone.origin ) && surv_pap_spot_clear( zone.origin ) )
                spots[spots.size] = zone.origin;
        }
    }

    return spots;
}

// ---- PACK-A-PUNCH METEOR (idea 2) ---------------------------------------------------------
surv_pap_meteor()
{
    level endon( "game_ended" );

    wait 2;     // let the "WAVE CLEAR" banner breathe

    spots = surv_pap_safe_spots();

    if ( spots.size == 0 )
    {
        iprintln( "^1PACK-A-PUNCH could not find a safe landing site this wave" );
        return;
    }

    i = surv_next_pap_index( spots.size );

    ground = surv_ground( spots[i] );
    landing = ground - ( 0, 0, 8 );               // slightly bury the base, keeping the machine usable
    sky    = ground + ( 900, 300, 3600 );          // comes in at an angle, not straight down

    crate = spawn( "script_model", sky );
    crate setmodel( level.surv.pap_model );
    crate.angles = ( 0, randomint( 360 ), 0 );
    level.surv.pap_crate = crate;       // tracked even while still in the air

    playsoundatposition( level.surv.snd_thunder_far, ground );

    // NOT makeusable() at any point: a linked (usable) entity discards moveto()
    crate moveto( landing, 3.2, 2.9, 0 );
    crate rotatevelocity( ( 240, 120, 0 ), 3.2 );

    // ⛔ the trail used to be playfx() of two LOOPING fires every 0.1 s -- 64 permanent fires
    // strung along the flight path. One carrier, linked to the crate, deleted on landing.
    trail = surv_attach_fx( crate, level.surv.fx_fire_big, 0 );
    t = 0;

    while ( t < 3.2 )
    {
        // a wave can start mid-fall: bin it rather than landing into a live wave
        if ( level.surv.phase != "intermission" || !isdefined( crate ) )
        {
            if ( isdefined( trail ) )
            {
                trail unlink();
                trail delete();
            }

            if ( isdefined( crate ) )
                crate delete();

            level.surv.pap_crate = undefined;
            return;
        }

        wait 0.1;
        t += 0.1;
    }

    if ( isdefined( trail ) )
    {
        trail unlink();
        trail delete();
    }

    // The phase can change during the final fall wait; never leave a hull in a live wave.
    if ( level.surv.phase != "intermission" || !isdefined( crate ) )
    {
        if ( isdefined( crate ) )
            crate delete();
        level.surv.pap_crate = undefined;
        return;
    }
    // Match MP PAP Native Hull V5: the visible machine and collider are separate entities.
    crate.angles = ( randomintrange( -4, 5 ), crate.angles[1], 0 );
    crate thread maps\mp\gametypes\_gameobjects::makesolid();
    level.surv.pap_hull = spawncollision( "zm_collision_perks1", "collider", landing, crate.angles );

    playfx( level.surv.fx_explode, ground );
    playfx( level.surv.fx_emp, ground );
    playsoundatposition( level.surv.snd_thunder, ground );
    earthquake( 0.6, 1.8, ground, 1200 );

    // The base fire is a LOOP: place it once and keep the handle, exactly as stock
    // dom.gsc::resetflagbaseeffect() does. surv_pap_depart() deletes it.
    level.surv.pap_fx = [];
    e = spawnfx( level.surv.fx_fire, ground + ( 0, 0, 2 ) );
    triggerfx( e );
    level.surv.pap_fx[level.surv.pap_fx.size] = e;

    // no light shaft (it read badly) -- the smoke column plus a compass marker instead
    level thread surv_pap_beacon( ground );

    v = spawnstruct();
    v.type    = "pap";
    v.title   = "PACK-A-PUNCH";
    v.origin  = landing;
    v.plinth  = crate;
    v.visible = ( level.surv.phase == "intermission" );
    v.prompt  = "Press ^3[{+activate}]^7 to ^3PACK-A-PUNCH^7 your weapon   ^7(4 tiers)";
    level.surv.pap = v;
    level thread surv_pap_shocks( v );

    if ( level.surv.enable_waypoints )
    {
        objective_add( level.surv.pap_objid, "active", landing );
        objective_icon( level.surv.pap_objid, "pack_hud_ub" );
    }

    if ( isdefined( level.surv.pap_wp ) )
    {
        level.surv.pap_wp.x = landing[0];
        level.surv.pap_wp.y = landing[1];
        level.surv.pap_wp.z = landing[2] + 64;
        level.surv.pap_wp.alpha = 0.85;
    }

}

surv_pap_depart()
{
    // ⛔ ALWAYS stop the fx threads first. This used to return early when the struct was not
    // set yet -- exactly what happens when a wave starts while the meteor is still falling --
    // so "surv_pap_gone" never fired and the fire + sparks ran for the rest of the match.
    level notify( "surv_pap_gone" );
    // Remove BEFORE lifting the visual, including aborted landings and match-end cleanup.
    if ( isdefined( level.surv.pap_hull ) )
    {
        level.surv.pap_hull delete();
        level.surv.pap_hull = undefined;
    }
    wait 0.05;                          // let those threads actually exit

    if ( !isdefined( level.surv.pap ) )
    {
        // nothing landed (or it is still on the way down): bin the crate if one exists
        if ( isdefined( level.surv.pap_crate ) )
        {
            level.surv.pap_crate delete();
            level.surv.pap_crate = undefined;
        }

        return;
    }

    v = level.surv.pap;
    level.surv.pap = undefined;
    v.visible = 0;


    if ( level.surv.enable_waypoints )
        objective_state( level.surv.pap_objid, "invisible" );

    if ( isdefined( level.surv.pap_wp ) )
        level.surv.pap_wp.alpha = 0;

    // every fx entity the meteor spawned goes with it
    if ( isdefined( level.surv.pap_fx ) )
    {
        foreach ( e in level.surv.pap_fx )
        {
            if ( isdefined( e ) )
                e delete();
        }

        level.surv.pap_fx = [];
    }

    if ( !isdefined( v.plinth ) )
        return;

    c = v.plinth;
    c notify( "changing_solidness" );
    c notsolid();

    // 1. it charges: lifts off the ground, shaking and arcing
    playsoundatposition( level.surv.snd_thunder_far, v.origin );
    c moveto( v.origin + ( 0, 0, 40 ), 1.8, 0.4, 0.4 );
    c rotatevelocity( ( 0, 540, 0 ), 1.8 );
    earthquake( 0.25, 1.8, v.origin, 900 );

    for ( k = 0; k < 9; k++ )
    {
        playfx( level.surv.fx_spark, c.origin + ( randomintrange( -30, 30 ), randomintrange( -30, 30 ), randomintrange( 0, 40 ) ) );
        playfx( level.surv.fx_elec, c.origin );
        wait 0.2;
    }

    // 2. the burst. ⚠ NO fx_emp here: the EMP effect is a full white flash and, stacked with
    // the screen flash below, it washed the whole scene out.
    playfx( level.surv.fx_explode, v.origin );
    playsoundatposition( level.surv.snd_thunder, v.origin );
    earthquake( 0.6, 1.2, v.origin, 1400 );

    // 3. it launches back into the storm on a fire trail, spinning
    c moveto( v.origin + ( -900, -300, 4000 ), 2.2, 0.6, 0 );
    c rotatevelocity( ( 300, 200, 0 ), 2.2 );

    exhaust = surv_attach_fx( c, level.surv.fx_fire_big, 0 );
    t = 0;

    while ( t < 2.2 )
    {
        if ( isdefined( c ) )
            playfx( level.surv.fx_spark, c.origin );    // one-shot: safe to replay

        wait 0.1;
        t += 0.1;
    }

    if ( isdefined( exhaust ) )
    {
        exhaust unlink();
        exhaust delete();
    }

    if ( isdefined( c ) )
        c delete();

    level.surv.pap_crate = undefined;
}

// The care-package smoke column: a TIMED one-shot, so it is replayed while the crate is
// there and simply stops when the thread ends. Visible from across the map.
surv_pap_beacon( ground )
{
    level endon( "surv_pap_gone" );
    level endon( "game_ended" );

    for ( ;; )
    {
        playfx( level.surv.fx_smoke, ground + ( 0, 0, 8 ) );
        wait 6;
    }
}

// A looping fx that must FOLLOW a moving entity rides a linked script_model, the way the
// burning dogs carry theirs. Returns the carrier so the caller can delete it.
surv_attach_fx( ent, fxid, height )
{
    torch = spawn( "script_model", ent.origin + ( 0, 0, height ) );
    torch setmodel( "tag_origin" );
    torch.surv_fx = 1;
    torch linkto( ent );
    playfxontag( fxid, torch, "tag_origin" );
    return torch;
}

// Constant electrical shocks while the Pack-a-Punch is on the map: small sparks every beat,
// a bigger arc now and then (the same one-shot replay the storm uses on the dogs).
surv_pap_shocks( v )
{
    level endon( "surv_pap_gone" );
    level endon( "game_ended" );

    beat = 0;

    while ( isdefined( v.plinth ) )
    {
        o = v.plinth.origin;
        playfx( level.surv.fx_spark, o + ( randomintrange( -18, 18 ), randomintrange( -18, 18 ), randomintrange( 8, 32 ) ) );

        beat++;

        if ( beat % 4 == 0 )
            playfx( level.surv.fx_elec, o + ( 0, 0, 16 ) );

        wait 1.2;
    }
}

surv_pack_a_punch( v )
{
    self endon( "disconnect" );

    w = self getcurrentweapon();

    if ( !isdefined( w ) || w == "none" || surv_is_radio_weapon( w ) || surv_is_melee_weapon( w ) )
    {
        self playlocalsound( level.surv.snd_deny );
        self iprintln( "^1Hold the gun you want upgraded" );
        return;
    }

    if ( !isdefined( self.surv_pap ) )
        self.surv_pap = [];

    if ( !isdefined( self.surv_pap_tier ) )
        self.surv_pap_tier = [];

    key = surv_pap_key( w );
    tier = 0;

    if ( isdefined( self.surv_pap_tier[key] ) )
        tier = self.surv_pap_tier[key];

    if ( tier >= level.surv.pap_tier_max )
    {
        self playlocalsound( level.surv.snd_deny );
        self iprintln( "^1That weapon is fully upgraded (tier " + tier + ")" );
        return;
    }

    price = level.surv.pap_price * ( tier + 1 );       // each tier costs more

    if ( !self surv_try_spend( price ) )
    {
        self playlocalsound( level.surv.snd_deny );
        self iprintln( "^1Tier " + ( tier + 1 ) + " costs ^3$" + price );
        return;
    }

    tier++;

    // The imported Mark II has a real upgraded definition and native red glow/camo.
    // Preserve that appearance instead of overriding it with a retail camo index.
    upgraded = w;
    if ( key == "raygun_mark2_mp" )
        upgraded = "raygun_mark2_upgraded_mp";
    self takeweapon( w );
    if ( key == "raygun_mark2_mp" )
        self giveweapon( upgraded );
    else
        self giveweapon( upgraded, 0, level.surv.pap_camos[tier - 1] );
    self givemaxammo( upgraded );
    self switchtoweapon( upgraded );

    // This array belongs to this player. The canonical base key only follows this player's
    // weapon through +attachment variants; another player holding the same gun has a separate
    // self.surv_pap_tier array and receives no tier from this purchase.
    self.surv_pap_tier[key] = tier;
    self.surv_pap[ self.surv_pap.size ] = upgraded;
    if ( isdefined( self.surv_sidearm ) && self.surv_sidearm == w )
        self.surv_sidearm = upgraded;
    self.surv_weapon = upgraded;
    self surv_remember_radio_loadout();
    self surv_update_pap_hud( upgraded );

    playfx( level.surv.fx_spark, v.origin + ( 0, 0, 20 ) );
    self playlocalsound( level.surv.snd_promotion );
    self iprintlnbold( "^3PACK-A-PUNCH TIER " + tier + " ^7x" + level.surv.pap_tier_dmg[tier - 1] + " damage" );
}

// ---- ATTACHMENTS (Synergy's tables) --------------------------------------------------------
// ⭐ Synergy validates MULTI-attachment combinations against mp/attachmentTable.csv because
// those can be invalid. We apply exactly ONE attachment to the BASE weapon, drawn from the
// per-category list Synergy ships, so the resulting weapon name is always a real one.
surv_weapon_category( w )
{
    if ( issubstr( w, "tar21" ) || issubstr( w, "type95" ) || issubstr( w, "sig556" ) || issubstr( w, "sa58" )
         || issubstr( w, "hk416" ) || issubstr( w, "scar" ) || issubstr( w, "saritch" ) || issubstr( w, "xm8" )
         || issubstr( w, "an94" ) )
        return "ar";

    if ( issubstr( w, "mp7" ) || issubstr( w, "pdw57" ) || issubstr( w, "vector" ) || issubstr( w, "insas" )
         || issubstr( w, "qcw05" ) || issubstr( w, "evoskorpion" ) || issubstr( w, "peacekeeper" ) )
        return "smg";

    if ( issubstr( w, "mk48" ) || issubstr( w, "qbb95" ) || issubstr( w, "lsat" ) || issubstr( w, "hamr" ) )
        return "lmg";

    if ( issubstr( w, "svu" ) || issubstr( w, "dsr50" ) || issubstr( w, "ballista" ) || issubstr( w, "as50" ) )
        return "sniper";

    if ( issubstr( w, "870mcs" ) || issubstr( w, "saiga12" ) || issubstr( w, "ksg" ) || issubstr( w, "srm1216" ) )
        return "shotgun";

    if ( issubstr( w, "fiveseven" ) || issubstr( w, "fnp45" ) || issubstr( w, "beretta93r" ) || issubstr( w, "judge" )
         || issubstr( w, "kard" ) )
        return "pistol";

    if ( issubstr( w, "crossbow" ) )
        return "crossbow";

    return "";
}

surv_attachments_for( w )
{
    cat = surv_weapon_category( w );
    a = [];

    if ( cat == "ar" )
    {
        a[a.size] = "reflex";   a[a.size] = "fastads";  a[a.size] = "dualclip"; a[a.size] = "acog";
        a[a.size] = "grip";     a[a.size] = "stalker";  a[a.size] = "rangefinder"; a[a.size] = "steadyaim";
        a[a.size] = "sf";       a[a.size] = "holo";     a[a.size] = "silencer"; a[a.size] = "fmj";
        a[a.size] = "extclip";  a[a.size] = "mms";
    }
    else if ( cat == "smg" )
    {
        a[a.size] = "reflex";   a[a.size] = "steadyaim"; a[a.size] = "silencer"; a[a.size] = "dualclip";
        a[a.size] = "holo";     a[a.size] = "grip";      a[a.size] = "fastads";  a[a.size] = "fmj";
        a[a.size] = "extbarrel"; a[a.size] = "rangefinder"; a[a.size] = "stalker"; a[a.size] = "extclip";
        a[a.size] = "sf";       a[a.size] = "rf";        a[a.size] = "mms";
    }
    else if ( cat == "lmg" )
    {
        a[a.size] = "holo";     a[a.size] = "grip";      a[a.size] = "fmj";      a[a.size] = "reflex";
        a[a.size] = "fastads";  a[a.size] = "rangefinder"; a[a.size] = "stalker"; a[a.size] = "acog";
        a[a.size] = "steadyaim"; a[a.size] = "silencer";  a[a.size] = "vzoom"; a[a.size] = "extclip";
        a[a.size] = "dualoptic"; a[a.size] = "rf"; a[a.size] = "ir";
    }
    else if ( cat == "sniper" )
    {
        a[a.size] = "silencer"; a[a.size] = "swayreduc"; a[a.size] = "vzoom";   a[a.size] = "dualclip";
        a[a.size] = "fmj";      a[a.size] = "acog";      a[a.size] = "extclip"; a[a.size] = "steadyaim";
        a[a.size] = "ir";

        if ( issubstr( w, "ballista" ) )
            a[a.size] = "is";
    }
    else if ( cat == "shotgun" )
    {
        a[a.size] = "reflex";   a[a.size] = "extbarrel"; a[a.size] = "dualclip"; a[a.size] = "steadyaim";
        a[a.size] = "stalker";  a[a.size] = "silencer";  a[a.size] = "extclip"; a[a.size] = "fastads";
        a[a.size] = "mms";
    }
    else if ( cat == "pistol" )
    {
        a[a.size] = "reflex";   a[a.size] = "extclip";   a[a.size] = "steadyaim"; a[a.size] = "extbarrel";
        a[a.size] = "fmj";      a[a.size] = "dualclip";  a[a.size] = "silencer"; a[a.size] = "tacknife";
        a[a.size] = "dw";
    }
    else if ( cat == "crossbow" )
    {
        a[a.size] = "reflex"; a[a.size] = "acog"; a[a.size] = "ir";
        a[a.size] = "vzoom";
    }

    return a;
}

surv_buy_attachment( quiet )
{
    w = self getcurrentweapon();

    // in the menu the gun is holstered: fall back to whatever was in hand on opening
    if ( !isdefined( w ) || w == "none" || surv_is_melee_weapon( w ) )
    {
        if ( isdefined( self.surv_menu_weapon ) )
            w = self.surv_menu_weapon;
    }

    if ( !isdefined( w ) || w == "none" || surv_is_melee_weapon( w ) || surv_is_radio_weapon( w )
         || issubstr( w, "_dw_mp" ) )
    {
        if ( !isdefined( quiet ) || !quiet )
            self iprintln( "^1Hold the gun you want fitted" );

        return false;
    }

    base = strtok( w, "+" )[0];
    list = surv_attachments_for( base );

    if ( list.size == 0 )
    {
        if ( !isdefined( quiet ) || !quiet )
            self iprintln( "^1Nothing fits that weapon" );

        return false;
    }

    pick = list[ randomint( list.size ) ];
    fitted = base + "+" + pick;

    // Stock akimbo lives in its own weapon definition with the dual viewmodel/anims.
    if ( pick == "dw" )
        fitted = strtok( base, "_" )[0] + "_dw_mp";

    if ( fitted == w )
    {
        if ( !isdefined( quiet ) || !quiet )
            self iprintln( "^1It already has that. Try again" );

        return false;
    }

    self thread surv_fit_attachment( w, base, fitted, pick );
    return true;
}

// applied AFTER the menu closes -- the shop holds disableweapons(), and swapping the held
// weapon underneath that is what made this silently do nothing.
surv_fit_attachment( w, base, fitted, pick )
{
    self endon( "disconnect" );
    self endon( "death" );

    if ( isdefined( self.surv_shopping ) && self.surv_shopping )
        self waittill( "surv_shop_closed" );

    wait 0.6;

    if ( !isalive( self ) )
        return;

    stock = self getweaponammostock( w );
    clip  = self getweaponammoclip( w );
    self takeweapon( w );

    key = surv_pap_key( w );

    if ( isdefined( self.surv_pap_tier ) && isdefined( self.surv_pap_tier[key] ) )
        self giveweapon( fitted, 0, level.surv.pap_camos[ self.surv_pap_tier[key] - 1 ] );
    else
        self giveweapon( fitted );

    self setspawnweapon( fitted );
    self setweaponammostock( fitted, stock );
    self setweaponammoclip( fitted, clip );
    self switchtoweapon( fitted );
    self.surv_weapon = fitted;
    self surv_remember_radio_loadout();
    self surv_update_pap_hud( fitted );

    if ( self surv_pap_explosive_ready( fitted ) )
        self playlocalsound( level.surv.snd_attachment_explosive );

    self iprintln( "^2FITTED: ^7" + pick );
}

// ⚠ BACKSTOP: if the stock chain (killstreakwaiter -> usekillstreak -> triggerkillstreak)
// stays silent when the player pulls out a bought killstreak, call the killstreak's own use
// function directly -- which is exactly what triggerkillstreak() does. It stands down the
// moment the stock path fires, so a working chain never double-deploys.
surv_ks_backstop( type, weapon )
{
    self endon( "disconnect" );
    self endon( "death" );
    level endon( "game_ended" );

    for ( ;; )
    {
        self waittill( "weapon_change", w );

        if ( !isdefined( w ) || w != weapon )
            continue;

        self.surv_ks_fired = 0;
        self thread surv_ks_watch_fired();
        wait 0.4;

        if ( self.surv_ks_fired )
            return;                       // the stock path handled it

        if ( !isdefined( level.killstreaks ) || !isdefined( level.killstreaks[type] )
             || !isdefined( level.killstreaks[type].usefunction ) )
            return;

        [[ level.killstreaks[type].usefunction ]]( type );
        return;
    }
}

// ⛔ "held 1" proves the weapon reaches the player, so the failure is in USING it: the stock
// chain only reacts to a weapon_change it can see, and on this build pulling the killstreak
// out never produces one. Watch the killstreak button ourselves and fire the use function --
// the same call triggerkillstreak() makes.
surv_ks_deploy_watch()
{
    self notify( "surv_ks_deploy_watch" );
    self endon( "surv_ks_deploy_watch" );
    self endon( "disconnect" );
    self endon( "death" );
    level endon( "game_ended" );

    for ( ;; )
    {
        wait 0.05;

        if ( !isdefined( self.surv_ks_pending ) )
            return;

        if ( !self actionslotfourbuttonpressed() && !self inventorybuttonpressed() )
            continue;

        type = self.surv_ks_pending;

        if ( !isdefined( level.killstreaks ) || !isdefined( level.killstreaks[type] )
             || !isdefined( level.killstreaks[type].usefunction ) )
            return;

        self.surv_ks_pending = undefined;

        if ( [[ level.killstreaks[type].usefunction ]]( type ) )
        {
            self notify( "killstreak_used", type );

            if ( isdefined( self.surv_ks_pending_w ) && self hasweapon( self.surv_ks_pending_w ) )
                self takeweapon( self.surv_ks_pending_w );
        }
        else
            self iprintln( "^1The game refused that killstreak here" );

        while ( self actionslotfourbuttonpressed() || self inventorybuttonpressed() )
            wait 0.05;

        return;
    }
}

surv_ks_watch_fired()
{
    self endon( "disconnect" );
    self endon( "death" );
    self waittill( "killstreak_used" );
    self.surv_ks_fired = 1;
}

surv_is_radio_weapon( w )
{
    if ( !isdefined( level.surv_cat ) || !isdefined( level.surv_cat.armory ) )
        return false;

    foreach ( it in level.surv_cat.armory )
    {
        if ( it.id == w )
            return true;
    }

    return false;
}

// Attachment suffixes are part of the weapon string (for example judge_mp+tacknife).
// Only reject the actual combat knife base weapon; matching every string containing
// "knife" incorrectly blocks pistols fitted with the tactical-knife attachment.
surv_is_melee_weapon( w )
{
    if ( !isdefined( w ) || w == "none" )
        return false;

    return strtok( w, "+" )[0] == "knife_mp";
}

// Pack-a-Punched weapons deal double damage to the dogs. Wraps the stock actor damage
// callback (_callbacksetup sets it to _globallogic_actor::callback_actordamage).
surv_onactordamage( einflictor, eattacker, idamage, idflags, smeansofdeath, sweapon, vpoint, vdir, shitloc, psoffsettime, boneindex )
{
    if ( isdefined( eattacker ) && isplayer( eattacker ) && isdefined( eattacker.surv_pap_tier ) && isdefined( sweapon ) )
    {
        key = surv_pap_key( sweapon );

        if ( key != "" && isdefined( eattacker.surv_pap_tier[key] ) )
        {
            tier = eattacker.surv_pap_tier[key];
            idamage = int( idamage * level.surv.pap_tier_dmg[tier - 1] );
            // Actor damage is the authoritative dog-hit event in this MP mode. Dispatch the
            // upgraded weapon accent here so it does not depend on weapon_fired/bulletTrace
            // recognizing actors as player bullet targets.
            eattacker thread surv_pap_impact_effect( sweapon, vpoint );
        }
    }

    maps\mp\gametypes\_globallogic_actor::callback_actordamage( einflictor, eattacker, idamage, idflags,
                                                              smeansofdeath, sweapon, vpoint, vdir,
                                                              shitloc, psoffsettime, boneindex );
}

// ---- HARDPOINT OBJECTIVE (idea 10 -- replaces the boss bots) -------------------------------
surv_hardpoint_wave( wave )
{
    level endon( "game_ended" );
    level endon( "surv_wave_end" );

    if ( wave < level.surv.hp_first_wave || !isdefined( level.surv.hp_zones ) || level.surv.hp_zones.size == 0 )
        return;

    // ⛔ never on a special round -- two big events at once reads as noise, and the special
    // round is meant to be the thing you remember about that wave.
    if ( surv_special_for( wave ) != "" )
        return;

    if ( !isdefined( level.surv.hp_plan ) )
        level.surv.hp_plan = [];

    if ( !isdefined( level.surv.hp_plan[wave] ) )
    {
        // never two waves running, and only a minority of the rest
        back_to_back = ( isdefined( level.surv.hp_last_wave ) && level.surv.hp_last_wave == wave - 1 );
        level.surv.hp_plan[wave] = ( !back_to_back && randomint( 100 ) < 45 );
    }

    if ( !level.surv.hp_plan[wave] )
        return;

    wait level.surv.wave_spawn_delay + level.surv.hp_delay;

    if ( level.surv.phase != "combat" || level.surv.game_over )
        return;

    i = surv_next_hp_index( level.surv.hp_zones.size );
    z = level.surv.hp_zones[i];

    level.surv.hp_last_wave = wave;
    surv_set_visuals( z.visuals, 1 );                 // the map's own hardpoint models
    fx = undefined;                       // no placed fx -- the ring thread replays it

    // The stock boundary is drawn CLIENT-side from koth's own "hardpoint" clientfield, which
    // only koth registers (and koth.csc mirrors). A ring of blue smoke marks the edge instead.
    centre = z.origin;

    if ( isdefined( z.trig ) )
        centre = z.trig.origin;

    level.surv.hp_occupied = 0;
    surv_hardpoint_markers( z, 0 );
    surv_play_2d( level.surv.snd_hardpoint );
    maps\mp\gametypes\_globallogic_audio::leaderdialog( "koth_located", "allies" );

    if ( level.surv.enable_waypoints )
    {
        objective_add( level.surv.hp_objid, "active", z.origin );
        objective_icon( level.surv.hp_objid, "hardpoint_here_hud_ub" );
    }

    need = level.surv.hp_hold_time;
    held = 0;
    level.surv.hp_showing = 1;

    level thread surv_hardpoint_cleanup( z, fx );

    while ( held < need )
    {
        wait 1;

        inside = 0;

        foreach ( p in level.players )
        {
            if ( !isdefined( p ) || !isplayer( p ) || p is_bot() || !isalive( p ) )
                continue;

            if ( p istouching( z.trig ) )
                inside++;
        }

        if ( inside > 0 )
            held++;

        // the outline switches to its other marker while someone is stood in the zone
        // ⛔ `inside > 0 != x` does NOT parse as `(inside > 0) != x`. Without the brackets
        // the test was nonsense and the swap never fired.
        occupied = 0;

        if ( inside > 0 )
            occupied = 1;

        if ( occupied != level.surv.hp_occupied )
        {
            level.surv.hp_occupied = occupied;
            surv_hardpoint_markers( z, occupied );
        }

        foreach ( p in level.players )
        {
            if ( !isdefined( p ) || !isplayer( p ) || p is_bot() || !isdefined( p.surv_hud_cd ) )
                continue;

            // the timer is for whoever is holding the point, and stays off the banner
            if ( isalive( p ) && p istouching( z.trig ) )
            {
                p.surv_hud_cd_lbl settext( "HARDPOINT" );
                p.surv_hud_cd.alpha     = 1;
                p.surv_hud_cd_lbl.alpha = 1;
                p.surv_hud_cd setvalue( need - held );
            }
            else
            {
                p.surv_hud_cd.alpha     = 0;
                p.surv_hud_cd_lbl.alpha = 0;
            }
        }
    }

    reward = level.surv.hp_reward_base + wave * level.surv.hp_reward_step;

    foreach ( p in level.players )
    {
        if ( !isdefined( p ) || !isplayer( p ) || p is_bot() )
            continue;

        p surv_give_money( reward );

        if ( isalive( p ) )
        {
            foreach ( w in p getweaponslistprimaries() )
                p givemaxammo( w );
        }
    }

    iprintln( "^7HARDPOINT SECURED:  ^2+$" + reward );
    surv_play_2d( level.surv.snd_hardpoint_win );
    maps\mp\gametypes\_globallogic_audio::leaderdialog( "koth_secured", "allies" );
    level.surv.hp_showing = 0;
    level notify( "surv_hp_done" );

    // ⭐ holding the point wins the wave outright (user, 09-11): clear the field and satisfy
    // the quota so the normal wave-end path runs -- bonus, buy phase, everything.
    if ( level.surv.phase == "combat" && !level.surv.game_over )
    {
        iprintln( "^2THE PACK SCATTERS" );
        surv_clear_enemies();
        level.surv.wave_spawned = level.surv.wave_quota;
        level.surv.wave_kills   = level.surv.wave_quota;
    }
}

// ⭐ IDENTICAL TO koth.csc: for every edge-marker struct, place the fx its script_fxid names
// at the struct's own origin, oriented by anglestoforward( struct.angles ). `held` swaps every
// marker to koth's OTHER variant, so the outline visibly changes while the zone is occupied.
surv_hardpoint_markers( z, held )
{
    if ( isdefined( level.surv.hp_fx ) )
    {
        foreach ( e in level.surv.hp_fx )
        {
            if ( isdefined( e ) )
                e delete();
        }
    }

    level.surv.hp_fx = [];

    foreach ( vis in z.markers )
    {
        if ( !isdefined( vis.script_fxid ) || !isdefined( level.surv.fx_by_id[vis.script_fxid] ) )
            continue;

        fxid = level.surv.fx_by_id[vis.script_fxid];

        if ( held )
            fxid = level.surv.fx_hp_wndw;

        forward = ( 0, 0, 0 );

        if ( isdefined( vis.angles ) )
            forward = anglestoforward( vis.angles );

        e = spawnfx( fxid, vis.origin, forward );
        triggerfx( e );
        level.surv.hp_fx[level.surv.hp_fx.size] = e;
    }

    // only if the map gave us no markers at all does anything of ours get drawn
    if ( level.surv.hp_fx.size == 0 )
    {
        m = spawnfx( level.surv.fx_hp_marker, surv_ground( z.origin ) );
        triggerfx( m );
        level.surv.hp_fx[level.surv.hp_fx.size] = m;
    }
}

surv_hardpoint_cleanup( z, fx )
{
    level waittill_any( "surv_hp_done", "surv_wave_end", "game_ended" );

    // This cleanup thread owns the hardpoint exception state. Previously an unfinished
    // objective hit surv_wave_end after the worker's endon and left hp_showing set forever,
    // making every later out-of-bounds recovery use damage instead of teleportation.
    level.surv.hp_showing = 0;
    level.surv.hp_occupied = 0;

    surv_set_visuals( z.visuals, 0 );

    if ( isdefined( fx ) )
        fx delete();

    if ( isdefined( level.surv.hp_fx ) )
    {
        foreach ( e in level.surv.hp_fx )
        {
            if ( isdefined( e ) )
                e delete();
        }

        level.surv.hp_fx = [];
    }


    if ( level.surv.enable_waypoints )
        objective_state( level.surv.hp_objid, "invisible" );

    foreach ( p in level.players )
    {
        if ( !isdefined( p ) || !isplayer( p ) )
            continue;

        // Start a fresh grace window as the exception closes, and remember the current valid
        // location so the normal recovery mode resumes cleanly instead of snapping instantly.
        p.surv_last_seen_ms = gettime();
        p.surv_last_glitch_act_ms = 0;

        if ( isalive( p ) )
            p.lastbestloc = p.origin;

        if ( !isdefined( p.surv_hud_cd ) )
            continue;

        p.surv_hud_cd.alpha     = 0;
        p.surv_hud_cd_lbl.alpha = 0;
        p.surv_hud_cd_lbl settext( "NEXT WAVE" );
    }
}

// ---- DOWNED / REVIVE / GAME OVER ----------------------------------------------------------
// level.mayspawn: _globallogic_spawn::mayspawn() consults this before any respawn.
surv_mayspawn()
{
    if ( isdefined( self.surv_down ) && self.surv_down )
        return false;

    return true;
}

surv_solo()
{
    return ( surv_human_count() == 1 );
}

surv_human_count()
{
    humans = 0;

    foreach ( p in level.players )
    {
        if ( isdefined( p ) && isplayer( p ) && !p is_bot() )
            humans++;
    }

    return humans;
}

surv_mercy_revive()
{
    self endon( "disconnect" );

    self iprintlnbold( "^3SECOND WIND ^7one per match" );
    wait 5;

    if ( level.surv.game_over )
        return;

    level surv_revive( self );
}

surv_quick_self_revive( instant )
{
    self endon( "disconnect" );
    // Reserve the revive before yielding so both game-over watchers know this solo player
    // is coming back. Without this latch the once-per-second watcher could end the match
    // during the five-second Quick Revive delay.
    self.surv_self_reviving = 1;
    self iprintlnbold( "^3QUICK REVIVE" );
    if ( instant )
        wait 0.1;
    else
        wait 5;

    if ( level.surv.game_over )
    {
        self.surv_self_reviving = 0;
        return;
    }

    level surv_revive( self );
    // spawnclient() is threaded, so keep the reservation until the engine has actually made
    // the player alive. Otherwise the all-down watcher can win the few-frame spawn race.
    for ( i = 0; i < 100 && !isalive( self ); i++ )
        wait 0.05;

    self.surv_self_reviving = 0;

    if ( isalive( self ) )
        level surv_refresh_dog_targets();
    else
        level thread surv_check_all_down();
}

// A self-revive reuses the player entity but not the actor combat state associated with the old
// life. Drop every dog's cached enemy and immediately seed a fresh path goal; the normal hunt
// loop then resumes ownership without waiting up to its next 2.5-second tick.
surv_refresh_dog_targets()
{
    foreach ( d in getentarray( "attack_dog", "targetname" ) )
    {
        if ( !isdefined( d ) || !isalive( d ) )
            continue;

        if ( isdefined( d.enemy ) )
            d clearentitytarget();

        target = surv_nearest_human( d.origin );

        if ( !isdefined( target ) )
            continue;

        node = getnearestnode( target.origin );

        if ( isdefined( node ) )
            d setgoalnode( node );
    }
}

// A downed player drops a terminal where they fell. Squadmates hold USE beside it.
surv_drop_revive_terminal()
{
    self endon( "disconnect" );

    if ( isdefined( self.surv_rev_ent ) )
        return;

    // Ground-level tags. If the death occurred on a vendor, move the revive interaction out
    // of the vendor's use footprint so USE can never open the shop instead of reviving.
    spot = surv_safe_revive_spot( self.origin );
    e = spawn( "script_model", spot );
    e setmodel( "p6_dogtags_friend" );
    e.angles = ( 0, randomint( 360 ), 0 );
    e thread surv_revive_tag_bounce( spot );
    e.surv_rev_owner = self;
    self.surv_rev_ent = e;

    // Match the existing 96-unit custom prompt exactly: stock useholdthink cancels whenever
    // the player is not touching this trigger, even though the prompt itself accepted them.
    trigger = spawn( "trigger_radius_use", spot, 0, 96, 64 );
    visuals = [];
    visuals[0] = e;
    obj = maps\mp\gametypes\_gameobjects::createuseobject( "allies", trigger, visuals,
                                                            ( 0, 0, 16 ), &"MP_DEFUSING_EXPLOSIVE" );
    obj maps\mp\gametypes\_gameobjects::allowuse( "friendly" );
    obj maps\mp\gametypes\_gameobjects::setusetime( level.surv.revive_hold );
    obj maps\mp\gametypes\_gameobjects::setusetext( &"MP_DEFUSING_EXPLOSIVE" );
    obj maps\mp\gametypes\_gameobjects::setvisibleteam( "friendly" );
    obj maps\mp\gametypes\_gameobjects::set3dicon( "friendly", "revive_me_hud_ub" );
    // This use object supplies an objective name so _gameobjects treats it as "new style".
    // In that mode stock set2dicon/set3dicon return without applying either shader. Bind the
    // revive material to the real objective instead; that drives both compass and full map.
    obj maps\mp\gametypes\_gameobjects::set2dicon( "friendly", "revive_me_hud_ub" );
    objective_icon( obj.objectiveid, "revive_me_hud_ub" );
    objective_position( obj.objectiveid, spot + ( 0, 0, 16 ) );
    obj maps\mp\gametypes\_gameobjects::setflags( 1 );
    obj.useweapon = "briefcase_bomb_defuse_mp";
    obj.onbeginuse = ::surv_revive_begin;
    obj.onenduse = ::surv_revive_end;
    obj.onuse = ::surv_revive_used;
    obj.surv_rev_owner = self;
    e.surv_rev_obj = obj; // lets the existing custom prompt drive this stock use object
    self.surv_rev_obj = obj;
    level.surv.revive_objects[level.surv.revive_objects.size] = obj;
    level thread surv_revive_disconnect_watch( self, obj );
}

// The victim is spectating after death, so entity-attached battle chatter would originate at
// the spectator camera. Build the same faction/voice aliases stock battle chatter uses, but
// emit them spatially from the revive tags for teammates who are actually nearby.
surv_safe_revive_spot( origin )
{
    spot = surv_ground( origin );

    if ( isdefined( level.surv_vendors ) )
    {
        foreach ( v in level.surv_vendors )
        {
            if ( !isdefined( v.origin ) || distance( spot, v.origin ) >= 120 )
                continue;

            away = ( spot[0] - v.origin[0], spot[1] - v.origin[1], 0 );
            d = distance( ( 0, 0, 0 ), away );

            if ( d < 1 )
            {
                dirs = [];
                dirs[0] = ( 1, 0, 0 );
                dirs[1] = ( -1, 0, 0 );
                dirs[2] = ( 0, 1, 0 );
                dirs[3] = ( 0, -1, 0 );
                away = dirs[randomint( dirs.size )];
            }
            else
                away = vectorscale( away, 1.0 / d );

            spot = surv_ground( v.origin + vectorscale( away, 140 ) );
        }
    }

    return spot + ( 0, 0, 18 );
}

// Kill Confirmed-style twelve-unit bounce, slowed to a six-second complete rotation so the
// paired tags remain readable instead of looking like a propeller.
surv_revive_tag_bounce( base )
{
    self endon( "death" );
    top = base + ( 0, 0, 12 );

    for ( ;; )
    {
        self moveto( top, 1.2, 0.15, 0.15 );
        self rotateyaw( 72, 1.2 );
        wait 1.2;
        self moveto( base, 1.2, 0.15, 0.15 );
        self rotateyaw( 72, 1.2 );
        wait 1.2;
    }
}

surv_revive_begin( player )
{
    player.surv_reviving = 1;
    player.isdefusing = 1;

    if ( player surv_has_pro_perk( "QUICK REVIVE" ) )
        self maps\mp\gametypes\_gameobjects::setusetime( 0.1 );
    else if ( player surv_has_perk_label( "QUICK REVIVE" ) )
        self maps\mp\gametypes\_gameobjects::setusetime( level.surv.revive_hold * 0.5 );
    else
        self maps\mp\gametypes\_gameobjects::setusetime( level.surv.revive_hold );

    player playsound( "mpl_sd_bomb_defuse" );
    player playsound( "fly_bomb_raise_plr" );
}

surv_revive_end( team, player, result )
{
    if ( !isdefined( player ) )
        return;

    player.surv_reviving = 0;
    player.isdefusing = 0;
    player notify( "event_ended" );
}

surv_revive_used( player )
{
    if ( !isdefined( self.surv_rev_owner ) )
        return;

    owner = self.surv_rev_owner;

    if ( !isdefined( owner.surv_down ) || !owner.surv_down )
        return;

    level thread surv_finish_revive( owner, player );
}

surv_finish_revive( owner, reviver )
{
    wait 0.05; // let _gameobjects finish releasing its claimed trigger first

    if ( !isdefined( owner ) || !isdefined( owner.surv_down ) || !owner.surv_down )
        return;

    level surv_revive( owner );

    if ( isdefined( reviver ) )
    {
        reviver playlocalsound( "mpl_killconfirm_tags_pickup" );
        reviver iprintln( "^2You revived a squadmate" );
    }

    owner iprintlnbold( "^2BACK ON YOUR FEET" );
}

surv_destroy_revive_object( obj )
{
    if ( !isdefined( obj ) || isdefined( obj.surv_cleared ) )
        return;

    obj.surv_cleared = 1;
    objid = obj.objectiveid;
    objective_state( objid, "invisible" );
    obj maps\mp\gametypes\_gameobjects::destroyobject( 1, 1 );
    maps\mp\gametypes\_gameobjects::releaseobjid( objid );
}

surv_revive_disconnect_watch( owner, obj )
{
    owner waittill( "disconnect" );
    level surv_destroy_revive_object( obj );
}

surv_clear_all_revive_terminals()
{
    if ( !isdefined( level.surv.revive_objects ) )
        return;

    foreach ( obj in level.surv.revive_objects )
        level surv_destroy_revive_object( obj );

    foreach ( p in level.players )
    {
        if ( !isdefined( p ) || !isplayer( p ) )
            continue;

        p.surv_rev_ent = undefined;
        p.surv_rev_obj = undefined;
    }
}

surv_revive_game_end_cleanup()
{
    level waittill( "game_ended" );
    surv_clear_wave_radio();
    surv_clear_all_revive_terminals();
}

// Everything that ends a down state routes through here, so the world never keeps a terminal
// for a player who is already back up.
surv_clear_revive_terminal( p )
{
    if ( !isdefined( p ) )
        return;

    if ( isdefined( p.surv_rev_obj ) )
        level surv_destroy_revive_object( p.surv_rev_obj );

    p.surv_rev_ent = undefined;
    p.surv_rev_obj = undefined;
}

surv_revive( p )
{
    level surv_clear_revive_terminal( p );

    p.surv_down = 0;
    p surv_force_allies_team();
    p thread maps\mp\gametypes\_globallogic_spawn::spawnclient();
}

surv_revive_all_down()
{
    foreach ( p in level.players )
    {
        if ( !isdefined( p ) || !isplayer( p ) || p is_bot() )
            continue;

        if ( isdefined( p.surv_down ) && p.surv_down && !isalive( p ) )
            surv_revive( p );
    }
}

// Fired from the death hook: ends the game the moment the last human is down.
surv_check_all_down()
{
    level endon( "game_ended" );

    wait 0.05;      // let the death finish registering

    if ( level.surv.game_over )
        return;

    humans = 0;
    down   = 0;
    pending_self_revive = 0;

    foreach ( p in level.players )
    {
        if ( !isdefined( p ) || !isplayer( p ) || p is_bot() )
            continue;

        humans++;

        if ( isdefined( p.surv_down ) && p.surv_down )
            down++;

        if ( isdefined( p.surv_self_reviving ) && p.surv_self_reviving )
            pending_self_revive++;
    }

    if ( humans == 0 || down < humans || pending_self_revive > 0 )
        return;

    level thread surv_begin_game_over();
}
