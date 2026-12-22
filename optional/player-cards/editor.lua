-- CALLING CARDS / EMBLEM BACKGROUNDS. The stock screen (ui_mp/T6/EmblemBackgroundSelector.lua) builds its
-- 3 x 7 window with the UIElement method setupEmblemBackgrounds (t6mp 006c6c50), which this client still
-- traps ("drawing nothing"). That body (lui_element_hud.cpp) forwards the six arguments to
-- CoD.uncSetupEmblemBackgrounds, published below; the engine's method table answers the Lua lookup first,
-- so no metatable patch is needed.
--
-- Every cell is one background of the tab, at the tab's own page geometry (GridWidth / GridHeight and the
-- rows/columns per page); the art is UIExpression.EmblemBackgroundMaterial(controller, id), which reads the
-- material the seam stored for that id from mp/emblemsOrBackings.csv column 3.
--
-- MEASURED on the retail 1600 x 900 capture (design space 1280 x 720, 1.25 px per design px), first card:
--   card   170 x 66   -- 12 px gap to the next column, 1 px grey-blue line on the edge
--   art    160 x 40   -- 4:1, the screen's EmblemBackgroundAspectRatio (:10), centred in the card
--   well   5 px left/right and 13 px above/below the art, colour ~(30, 30, 30)
--   selected card: the same edge drawn 2 px in orange (228, 109, 30) instead of the grey-blue line.
-- The art keeps its own 4:1 shape: stretching it over the whole card (2.6:1) is what made the grid look
-- squashed and blurry in the 2026-12-02 rounds.
--
-- No mouse handler on a cell: the client's element events never fire on these cells, so the tab's own
-- handlers hit-test the grid (emblemGridIndexAt) and dispatch selection_changed / selection_clicked.
-- The root consumes "mouseup" and RE-SENDS it to the element under the cursor as "leftmouseup"
-- (lua_dump/ui/LUI/LUIElement.lua, handleMouseButton), which is why a "mouseup" handler alone never ran
-- and no card could be clicked: both names are registered, and x / y are the same design-space point as
-- designX / designY (fallbacks keep the hit test working whichever pair the event carries).
local EMBLEM_CARD_INSET_X = 6 -- cell edge -> card edge, design px (retail: 182 column, 170 card)
local EMBLEM_CARD_INSET_Y = 3 -- retail: 70 row pitch, 66 card
local EMBLEM_ART_INSET = 5    -- card edge -> art edge, horizontally
-- The pane's big card, retail's EmblemBackgroundPreviewWidth x PreviewHeight (240 x 60, :11-12), sits
-- EMBLEM_PREVIEW_GAP above challengeName's top (BackgroundTitleY, :6) and on the pane's own left edge.
local EMBLEM_PREVIEW_GAP = 27

-- NOT RETAIL (2026-12-03): the card names the game files here do not carry. Retail names a card
-- from the challenge table (EmblemBackgroundSelector.lua:117 -> GetChallengeInformation, :398-470): the
-- backing is linked to a mp/statsmilestones row, and the row's title is localised with the item name in
-- the &&2 argument slot ("&&2 Expert" + "KAP-40" -> "KAP-40 Expert"). This client has no emblem-challenge
-- lookup asset, so Engine.GetChallengeInfoByEmblemOrBackingId answers nil and the pane fell back to the
-- raw key ("EM_BACK_ELITE_MEMBER", "EM_BACK_maxlevel_kard"). The names below were generated OFFLINE from
-- that same data -- mp/statsmilestones1..4.csv (which row awards which backing), each row's title key and
-- the item name from weapon/attachment/killstreak tables -- and are the strings the localised English
-- files hold. The 239 backings that DO localise (countries, arts, DLC) are not repeated here.
local EMBLEM_CARD_NAMES = [==[
EM_BACK_CH_126_killstreak_ai_tank_drop=A.G.R. Kills
EM_BACK_CH_126_killstreak_auto_turret=Sentry Gun Kills
EM_BACK_CH_126_killstreak_dogs=K9 Unit Kills
EM_BACK_CH_126_killstreak_m32=War Machine Kills
EM_BACK_CH_126_killstreak_minigun=Death Machine Kills
EM_BACK_CH_126_killstreak_rcbomb=RC-XD Kills
EM_BACK_CH_130_killstreak_helicopter_comlink=Stealth Chopper Kills
EM_BACK_CH_130_killstreak_helicopter_guard=Escort Drone Kills
EM_BACK_CH_130_killstreak_helicopter_player_gunner=VTOL Warship Kills
EM_BACK_CH_130_killstreak_missile_drone=Hunter Killer Kills
EM_BACK_CH_130_killstreak_missile_swarm=Swarm Kills
EM_BACK_CH_130_killstreak_planemortar=Lightning Strike Kills
EM_BACK_CH_130_killstreak_qrdrone=Dragonfire Kills
EM_BACK_CH_130_killstreak_remote_missile=Hellstorm Missile Kills
EM_BACK_CH_130_killstreak_remote_mortar=Lodestar Kills
EM_BACK_CH_130_killstreak_straferun=Warthog Kills
EM_BACK_CH_199=Primary Mastery
EM_BACK_CH_200=Secondary Mastery
EM_BACK_CH_201=Weapons Mastery
EM_BACK_CH_266_reflex=Reflex Sight Master
EM_BACK_CH_277_acog=ACOG Sight Master
EM_BACK_CH_288_holo=EOTech Sight Master
EM_BACK_CH_299_dualoptic=Hybrid Optic Master
EM_BACK_CH_304_ir=Dual Band Scope Kills
EM_BACK_CH_304_is=Iron Sight Kills
EM_BACK_CH_304_mms=Millimeter Scanner Kills
EM_BACK_CH_304_rangefinder=Target Finder Kills
EM_BACK_CH_304_swayreduc=Ballistics CPU Kills
EM_BACK_CH_304_vzoom=Variable Zoom Scope Kills
EM_BACK_CH_309_dw=Dual Wield Kills
EM_BACK_CH_309_extbarrel=Long Barrel Kills
EM_BACK_CH_309_extclip=Extended Mag Kills
EM_BACK_CH_309_rf=Rapid Fire Kills
EM_BACK_CH_309_silencer=Suppressor Kills
EM_BACK_CH_309_steadyaim=Laser Sight Kills
EM_BACK_CH_314_fastads=Quickdraw Handle Kills
EM_BACK_CH_314_grip=Fore Grip Kills
EM_BACK_CH_314_stalker=Adjustable Stock Kills
EM_BACK_CH_319_weapon_grenadelauncher=Grenade Launcher Kills
EM_BACK_CH_324_bouncingbetty=Bouncing Betty Kills
EM_BACK_CH_324_claymore=Claymore Kills
EM_BACK_CH_324_frag_grenade=Frag Grenade Kills
EM_BACK_CH_324_hatchet=Combat Axe Kills
EM_BACK_CH_324_satchel_charge=C4 Kills
EM_BACK_CH_324_sticky_grenade=Semtex Kills
EM_BACK_CH_329_sf=Select Fire
EM_BACK_CH_334=Full Metal Jacket
EM_BACK_CH_339=Fast Mag
EM_BACK_CH_344=Tactical Knife
EM_BACK_CH_349=Shock Charge
EM_BACK_CH_354=EMP Grenade
EM_BACK_CH_359=Concussion
EM_BACK_CH_364=Flashbang
EM_BACK_CH_369=Smoke Grenade
EM_BACK_CH_374=Tactical Insertion
EM_BACK_CH_379=Sensor Grenade
EM_BACK_CH_384=Trophy System
EM_BACK_CH_389=Black Hat
EM_BACK_CH_394=Flak Jacket
EM_BACK_CH_399=Ghost
EM_BACK_CH_404=Blind Eye
EM_BACK_CH_409=Hardline
EM_BACK_CH_414=Lightweight
EM_BACK_CH_419=Cold Blooded
EM_BACK_CH_424=Hard Wired
EM_BACK_CH_429=Scavenger
EM_BACK_CH_434=Fast Hands
EM_BACK_CH_439=Toughness
EM_BACK_CH_444=Engineer
EM_BACK_CH_449=Dead Silence
EM_BACK_CH_454=Extreme Conditioning
EM_BACK_CH_459=Tactical Mask
EM_BACK_CH_464=Dexterity
EM_BACK_CH_469=Awareness
EM_BACK_CH_474_bonuscard_primary_gunfighter=Primary Gunfighter
EM_BACK_CH_479_bonuscard_secondary_gunfighter=Secondary Gunfighter
EM_BACK_CH_484_bonuscard_overkill=Overkill
EM_BACK_CH_489_bonuscard_danger_close=Danger Close
EM_BACK_CH_494_bonuscard_two_tacticals=Tactician
EM_BACK_CH_499_bonuscard_perk_1_greed=Perk 1 Greed
EM_BACK_CH_504_bonuscard_perk_2_greed=Perk 2 Greed
EM_BACK_CH_509_bonuscard_perk_3_greed=Perk 3 Greed
EM_BACK_CH_514=X Ray Vision
EM_BACK_CH_517=Spotter
EM_BACK_CH_520=Laid to Rest
EM_BACK_CH_523=Stalking Prey
EM_BACK_CH_535=Boot Camp Graduate
EM_BACK_CH_538=Bloodthirsty Killer
EM_BACK_CH_541=Merciless Killer
EM_BACK_CH_544=Ruthless Killer
EM_BACK_CH_547=Relentless Killer
EM_BACK_CH_549=Nuclear Killer
EM_BACK_CH_552=Double Killer
EM_BACK_CH_555=Triple Killer
EM_BACK_CH_559=Mega Killer
EM_BACK_CH_560=Ultra Killer
EM_BACK_CH_561=Chain Killer
EM_BACK_CH_564=Feed Greed
EM_BACK_CH_565=Master Killer
EM_BACK_CH_568=Backfire
EM_BACK_CH_571=Heartbreaker
EM_BACK_CH_574=From the Grave
EM_BACK_CH_577=Sneak Attack
EM_BACK_CH_580=Unforgiving
EM_BACK_CH_583=Sticky Bomber
EM_BACK_CH_592=Master of Humiliation
EM_BACK_CH_595=Master Chef
EM_BACK_CH_608=Return to Sender
EM_BACK_CH_611=Movie Star
EM_BACK_CH_615=Situational Awareness
EM_BACK_CH_627=Precision Master
EM_BACK_CH_632=Grizzled Veteran
EM_BACK_CH_637=Career Wins
EM_BACK_CH_642=Top 3 Player
EM_BACK_CH_647=Hardcore Veteran
EM_BACK_CH_653=Hardcore Vanquisher
EM_BACK_CH_657=Hardcore Superior
EM_BACK_CH_662=Multi-Team Veteran
EM_BACK_CH_667=Multi-Team Vanquisher
EM_BACK_CH_672=Multi-Team Superior
EM_BACK_CH_673=Operations Master
EM_BACK_CH_678=Career Kills
EM_BACK_CH_683=Career Headshots
EM_BACK_CH_688_killstreak=Scorestreak Kills
EM_BACK_CH_688_weapon_assault=Assault Rifle Kills
EM_BACK_CH_688_weapon_cqb=Shotgun Kills
EM_BACK_CH_688_weapon_lmg=Machine Gun Kills
EM_BACK_CH_688_weapon_pistol=Pistol Kills
EM_BACK_CH_688_weapon_smg=SMG Kills
EM_BACK_CH_688_weapon_sniper=Sniper Rifle Kills
EM_BACK_CH_693=Scorestreak Assist
EM_BACK_CH_700=Tri-Bolt Kills
EM_BACK_CH_770_conf=Veteran
EM_BACK_CH_770_ctf=Veteran
EM_BACK_CH_770_dem=Veteran
EM_BACK_CH_770_dm=Veteran
EM_BACK_CH_770_dom=Veteran
EM_BACK_CH_770_hq=Veteran
EM_BACK_CH_770_sd=Veteran
EM_BACK_CH_770_tdm=Veteran
EM_BACK_CH_773_conf=Superior
EM_BACK_CH_773_ctf=Superior
EM_BACK_CH_773_dem=Superior
EM_BACK_CH_773_dm=Superior
EM_BACK_CH_773_dom=Superior
EM_BACK_CH_773_gun=Superior
EM_BACK_CH_773_hq=Superior
EM_BACK_CH_773_koth=Superior
EM_BACK_CH_773_oic=Superior
EM_BACK_CH_773_sas=Superior
EM_BACK_CH_773_sd=Superior
EM_BACK_CH_773_shrp=Superior
EM_BACK_CH_773_tdm=Superior
EM_BACK_CH_776_dm=Top Player
EM_BACK_CH_779_conf=Wins
EM_BACK_CH_779_ctf=Wins
EM_BACK_CH_779_dem=Wins
EM_BACK_CH_779_dm=Wins
EM_BACK_CH_779_dom=Wins
EM_BACK_CH_779_gun=Wins
EM_BACK_CH_779_hq=Wins
EM_BACK_CH_779_koth=Wins
EM_BACK_CH_779_oic=Wins
EM_BACK_CH_779_sas=Wins
EM_BACK_CH_779_sd=Wins
EM_BACK_CH_779_shrp=Wins
EM_BACK_CH_779_tdm=Wins
EM_BACK_CH_782_dem=Destroyer
EM_BACK_CH_782_sd=Destroyer
EM_BACK_CH_785_ctf=Aggression
EM_BACK_CH_785_dom=Aggression
EM_BACK_CH_785_hq=Aggression
EM_BACK_CH_788_ctf=Flag Warden
EM_BACK_CH_791_ctf=Assault
EM_BACK_CH_791_dem=Assault
EM_BACK_CH_791_dom=Assault
EM_BACK_CH_791_hq=Assault
EM_BACK_CH_794_ctf=Defender
EM_BACK_CH_794_dem=Defender
EM_BACK_CH_794_dom=Defender
EM_BACK_CH_794_hq=Defender
EM_BACK_CH_797_dem=Bomb Defuser
EM_BACK_CH_797_sd=Bomb Defuser
EM_BACK_CH_803=Actionable Intel
EM_BACK_CH_806=Baked to Perfection
EM_BACK_CH_809=Counter Intelligence
EM_BACK_CH_812=Eyes in the Sky
EM_BACK_CH_815=Down and Out
EM_BACK_CH_819=UAV Support
EM_BACK_CH_823=Guardian Support
EM_BACK_CH_827=Counter UAV Support
EM_BACK_CH_831=EMP Support
EM_BACK_CH_835=Orbital VSAT Support
EM_BACK_CH_859_dm=Nuked Out
EM_BACK_CH_868_ctf=Assasination
EM_BACK_CH_871_ctf=Escort
EM_BACK_CH_880_dom=Trip Cap
EM_BACK_CH_904=Junkyard
EM_BACK_CH_908=Anti-Air Specialist
EM_BACK_CH_940_tdm=Team Deathmatch Master
EM_BACK_CH_941_dm=Free-For-All Master
EM_BACK_CH_942_dom=Domination Master
EM_BACK_CH_943_sd=Search & Destroy Master
EM_BACK_CH_944_dem=Demolition Master
EM_BACK_CH_945_ctf=Capture the Flag Master
EM_BACK_CH_946_hq=Headquarters Master
EM_BACK_CH_947_koth=Hardpoint Master
EM_BACK_CH_948_conf=Kill Confirmed Master
EM_BACK_CH_949_shrp=Sharpshooter Master
EM_BACK_CH_950_sas=Sticks and Stones Master
EM_BACK_CH_951_oic=One in the Chamber Master
EM_BACK_CH_952_gun=Gun Game Master
EM_BACK_DRAGONFIRE=Dragonfire
EM_BACK_ELITE_FOUNDER=Elite Founder
EM_BACK_ELITE_MEMBER=Elite Member
EM_BACK_FRESH_START=Fresh Start
EM_BACK_NUKETOWN_2025=Nuketown 2025
EM_BACK_NUKETOWN_Z=Nuketown Zombies
EM_BACK_ROXANN=Roxann
EM_BACK_SEASONPASS=The Deuce
EM_BACK_expert_870mcs=R870 MCS Expert
EM_BACK_expert_an94=AN-94 Expert
EM_BACK_expert_as50=XPR-50 Expert
EM_BACK_expert_ballista=Ballista Expert
EM_BACK_expert_beretta93r=B23R Expert
EM_BACK_expert_crossbow=Crossbow Expert
EM_BACK_expert_dsr50=DSR 50 Expert
EM_BACK_expert_evoskorpion=Skorpion EVO Expert
EM_BACK_expert_fhj18=FHJ-18 AA Expert
EM_BACK_expert_fiveseven=Five-seven Expert
EM_BACK_expert_fnp45=Tac-45 Expert
EM_BACK_expert_hamr=HAMR Expert
EM_BACK_expert_hk416=M27 Expert
EM_BACK_expert_insas=MSMC Expert
EM_BACK_expert_judge=Executioner Expert
EM_BACK_expert_kard=KAP-40 Expert
EM_BACK_expert_knife_ballistic=Ballistic Knife Expert
EM_BACK_expert_ksg=KSG Expert
EM_BACK_expert_lsat=LSAT Expert
EM_BACK_expert_mk48=Mk 48 Expert
EM_BACK_expert_mp7=MP7 Expert
EM_BACK_expert_pdw57=PDW-57 Expert
EM_BACK_expert_peacekeeper=Peacekeeper Expert
EM_BACK_expert_qbb95=QBB LSW Expert
EM_BACK_expert_qcw05=Chicom CQB Expert
EM_BACK_expert_riotshield=Assault Shield Expert
EM_BACK_expert_sa58=FAL OSW Expert
EM_BACK_expert_saiga12=S12 Expert
EM_BACK_expert_saritch=SMR Expert
EM_BACK_expert_scar=SCAR-H Expert
EM_BACK_expert_sig556=SWAT-556 Expert
EM_BACK_expert_smaw=SMAW Expert
EM_BACK_expert_srm1216=M1216 Expert
EM_BACK_expert_svu=SVU-AS Expert
EM_BACK_expert_tar21=MTAR Expert
EM_BACK_expert_type95=Type 25 Expert
EM_BACK_expert_usrpg=RPG Expert
EM_BACK_expert_vector=Vector K10 Expert
EM_BACK_expert_xm8=M8A1 Expert
EM_BACK_mastery_870mcs=R870 MCS Mastery
EM_BACK_mastery_an94=AN-94 Mastery
EM_BACK_mastery_as50=XPR-50 Mastery
EM_BACK_mastery_ballista=Ballista Mastery
EM_BACK_mastery_beretta93r=B23R Mastery
EM_BACK_mastery_crossbow=Crossbow Mastery
EM_BACK_mastery_dsr50=DSR 50 Mastery
EM_BACK_mastery_evoskorpion=Skorpion EVO Mastery
EM_BACK_mastery_fhj18=FHJ-18 AA Mastery
EM_BACK_mastery_fiveseven=Five-seven Mastery
EM_BACK_mastery_fnp45=Tac-45 Mastery
EM_BACK_mastery_hamr=HAMR Mastery
EM_BACK_mastery_hk416=M27 Mastery
EM_BACK_mastery_insas=MSMC Mastery
EM_BACK_mastery_judge=Executioner Mastery
EM_BACK_mastery_kard=KAP-40 Mastery
EM_BACK_mastery_knife_ballistic=Ballistic Knife Mastery
EM_BACK_mastery_ksg=KSG Mastery
EM_BACK_mastery_lsat=LSAT Mastery
EM_BACK_mastery_mk48=Mk 48 Mastery
EM_BACK_mastery_mp7=MP7 Mastery
EM_BACK_mastery_pdw57=PDW-57 Mastery
EM_BACK_mastery_peacekeeper=Peacekeeper Mastery
EM_BACK_mastery_qbb95=QBB LSW Mastery
EM_BACK_mastery_qcw05=Chicom CQB Mastery
EM_BACK_mastery_riotshield=Assault Shield Mastery
EM_BACK_mastery_sa58=FAL OSW Mastery
EM_BACK_mastery_saiga12=S12 Mastery
EM_BACK_mastery_saritch=SMR Mastery
EM_BACK_mastery_scar=SCAR-H Mastery
EM_BACK_mastery_sig556=SWAT-556 Mastery
EM_BACK_mastery_smaw=SMAW Mastery
EM_BACK_mastery_srm1216=M1216 Mastery
EM_BACK_mastery_svu=SVU-AS Mastery
EM_BACK_mastery_tar21=MTAR Mastery
EM_BACK_mastery_type95=Type 25 Mastery
EM_BACK_mastery_usrpg=RPG Mastery
EM_BACK_mastery_vector=Vector K10 Mastery
EM_BACK_mastery_xm8=M8A1 Mastery
EM_BACK_maxlevel_870mcs=R870 MCS Marksman
EM_BACK_maxlevel_an94=AN-94 Marksman
EM_BACK_maxlevel_as50=XPR-50 Marksman
EM_BACK_maxlevel_ballista=Ballista Marksman
EM_BACK_maxlevel_beretta93r=B23R Marksman
EM_BACK_maxlevel_crossbow=Crossbow Marksman
EM_BACK_maxlevel_dsr50=DSR 50 Marksman
EM_BACK_maxlevel_evoskorpion=Skorpion EVO Marksman
EM_BACK_maxlevel_fhj18=FHJ-18 AA Marksman
EM_BACK_maxlevel_fiveseven=Five-seven Marksman
EM_BACK_maxlevel_fnp45=Tac-45 Marksman
EM_BACK_maxlevel_hamr=HAMR Marksman
EM_BACK_maxlevel_hk416=M27 Marksman
EM_BACK_maxlevel_insas=MSMC Marksman
EM_BACK_maxlevel_judge=Executioner Marksman
EM_BACK_maxlevel_kard=KAP-40 Marksman
EM_BACK_maxlevel_knife_ballistic=Ballistic Knife Marksman
EM_BACK_maxlevel_ksg=KSG Marksman
EM_BACK_maxlevel_lsat=LSAT Marksman
EM_BACK_maxlevel_mk48=Mk 48 Marksman
EM_BACK_maxlevel_mp7=MP7 Marksman
EM_BACK_maxlevel_pdw57=PDW-57 Marksman
EM_BACK_maxlevel_peacekeeper=Peacekeeper Marksman
EM_BACK_maxlevel_qbb95=QBB LSW Marksman
EM_BACK_maxlevel_qcw05=Chicom CQB Marksman
EM_BACK_maxlevel_riotshield=Assault Shield Marksman
EM_BACK_maxlevel_sa58=FAL OSW Marksman
EM_BACK_maxlevel_saiga12=S12 Marksman
EM_BACK_maxlevel_saritch=SMR Marksman
EM_BACK_maxlevel_scar=SCAR-H Marksman
EM_BACK_maxlevel_sig556=SWAT-556 Marksman
EM_BACK_maxlevel_smaw=SMAW Marksman
EM_BACK_maxlevel_srm1216=M1216 Marksman
EM_BACK_maxlevel_svu=SVU-AS Marksman
EM_BACK_maxlevel_tar21=MTAR Marksman
EM_BACK_maxlevel_type95=Type 25 Marksman
EM_BACK_maxlevel_usrpg=RPG Marksman
EM_BACK_maxlevel_vector=Vector K10 Marksman
EM_BACK_maxlevel_xm8=M8A1 Marksman
]==]

IX.EMBLEM_CARD_FREE = [==[
EM_BACK_AFGHANISTAN=1
EM_BACK_AFTERLIFE=1
EM_BACK_ALBANIA=1
EM_BACK_ALGERIA=1
EM_BACK_ANDORRA=1
EM_BACK_ANGOLA=1
EM_BACK_ANTIGUA=1
EM_BACK_AQUA=1
EM_BACK_ARGENTINA=1
EM_BACK_ARMENIA=1
EM_BACK_ARMOR=1
EM_BACK_AUSTRALIA=1
EM_BACK_AUSTRIA=1
EM_BACK_AZERBAIJAN=1
EM_BACK_BAHAMAS=1
EM_BACK_BAHRAIN=1
EM_BACK_BANGLADESH=1
EM_BACK_BARBADOS=1
EM_BACK_BEAST=1
EM_BACK_BELARUS=1
EM_BACK_BELGIUM=1
EM_BACK_BELIZE=1
EM_BACK_BENIN=1
EM_BACK_BHUTAN=1
EM_BACK_BOLIVIA=1
EM_BACK_BOSNIA_HERZEGOVINA=1
EM_BACK_BOTSWANA=1
EM_BACK_BRAZIL=1
EM_BACK_BREACH=1
EM_BACK_BRUNEI=1
EM_BACK_BULGARIA=1
EM_BACK_BURUNDI=1
EM_BACK_CAMBODIA=1
EM_BACK_CAMEROON=1
EM_BACK_CANADA=1
EM_BACK_CAPE_VERDE=1
EM_BACK_CENTRAL_AFRICAN_REP=1
EM_BACK_CHAD=1
EM_BACK_CHILE=1
EM_BACK_CHINA=1
EM_BACK_COLOMBIA=1
EM_BACK_COMICS=1
EM_BACK_COMOROS=1
EM_BACK_CONGO=1
EM_BACK_CONGO_PR=1
EM_BACK_COSTA_RICA=1
EM_BACK_COTE_DIVOIRE=1
EM_BACK_CROATIA=1
EM_BACK_CUBA=1
EM_BACK_CYBERTRON=1
EM_BACK_CYPRUS=1
EM_BACK_CZECH_REPUBLIC=1
EM_BACK_DCOYOTE=1
EM_BACK_DENMARK=1
EM_BACK_DJIBOUTI=1
EM_BACK_DMH=1
EM_BACK_DOMINICA=1
EM_BACK_DOMINICAN_REPUBLIC=1
EM_BACK_DRAGON=1
EM_BACK_DRAGONFIRE=1
EM_BACK_ECUADOR=1
EM_BACK_EGYPT=1
EM_BACK_ELITE_FOUNDER=1
EM_BACK_ELITE_MEMBER=1
EM_BACK_EL_SALVADOR=1
EM_BACK_ENGLAND=1
EM_BACK_EQUITORIAL_GUINEA=1
EM_BACK_ERITREA=1
EM_BACK_ESTONIA=1
EM_BACK_ETHIOPIA=1
EM_BACK_FALKLAND_ISLANDS=1
EM_BACK_FAROE_ISLANDS=1
EM_BACK_FIJI=1
EM_BACK_FINLAND=1
EM_BACK_FRANCE=1
EM_BACK_GABON=1
EM_BACK_GAMBIA=1
EM_BACK_GEORGIA=1
EM_BACK_GERMANY=1
EM_BACK_GHANA=1
EM_BACK_GHOST=1
EM_BACK_GIBRALTAR=1
EM_BACK_GREECE=1
EM_BACK_GRENADA=1
EM_BACK_GUATEMALA=1
EM_BACK_GUINEA=1
EM_BACK_GUINEA_BISSAU=1
EM_BACK_GUYANA=1
EM_BACK_HAITI=1
EM_BACK_HONDURAS=1
EM_BACK_HUNGARY=1
EM_BACK_ICELAND=1
EM_BACK_INDIA=1
EM_BACK_INDONESIA=1
EM_BACK_IRAN=1
EM_BACK_IRAQ=1
EM_BACK_IRELAND=1
EM_BACK_ISLE_OF_MAN=1
EM_BACK_ISRAEL=1
EM_BACK_ITALY=1
EM_BACK_JAMAICA=1
EM_BACK_JAPAN=1
EM_BACK_JORDAN=1
EM_BACK_KAZAKHSTAN=1
EM_BACK_KENYA=1
EM_BACK_KIRIBATI=1
EM_BACK_KUWAIT=1
EM_BACK_KYRGYZSTAN=1
EM_BACK_LAOS=1
EM_BACK_LATVIA=1
EM_BACK_LEBANON=1
EM_BACK_LESOTHO=1
EM_BACK_LIBERIA=1
EM_BACK_LIBYA=1
EM_BACK_LIECHTENSTEIN=1
EM_BACK_LITHUANIA=1
EM_BACK_LUXEMBOURG=1
EM_BACK_MACEDONIA=1
EM_BACK_MADAGASCAR=1
EM_BACK_MALAWI=1
EM_BACK_MALAYSIA=1
EM_BACK_MALDIVES=1
EM_BACK_MALI=1
EM_BACK_MALTA=1
EM_BACK_MARSHALL_ISLANDS=1
EM_BACK_MASSACRE=1
EM_BACK_MAURITANIA=1
EM_BACK_MAURITIUS=1
EM_BACK_MEXICO=1
EM_BACK_MICRONESIA=1
EM_BACK_MOLDOVA=1
EM_BACK_MONACO=1
EM_BACK_MONGOLIA=1
EM_BACK_MONTENEGRO=1
EM_BACK_MOROCCO=1
EM_BACK_MOZAMBIQUE=1
EM_BACK_MYANMAR=1
EM_BACK_NAMIBIA=1
EM_BACK_NAURU=1
EM_BACK_NEPAL=1
EM_BACK_NETHERLANDS=1
EM_BACK_NEW_ZEALAND=1
EM_BACK_NICARAGUA=1
EM_BACK_NIGER=1
EM_BACK_NIGERIA=1
EM_BACK_NORTH_KOREA=1
EM_BACK_NORWAY=1
EM_BACK_NUKETOWN_2025=1
EM_BACK_NUKETOWN_Z=1
EM_BACK_N_IRELAND=1
EM_BACK_OCTANE=1
EM_BACK_OMAN=1
EM_BACK_PAKISTAN=1
EM_BACK_PALAU=1
EM_BACK_PANAMA=1
EM_BACK_PAP=1
EM_BACK_PAPUA_NEW_GUINEA=1
EM_BACK_PARAGUAY=1
EM_BACK_PERU=1
EM_BACK_PHILIPPINES=1
EM_BACK_POLAND=1
EM_BACK_PORTUGAL=1
EM_BACK_QATAR=1
EM_BACK_RETICLE_11=1
EM_BACK_RETICLE_12=1
EM_BACK_RETICLE_13=1
EM_BACK_RETICLE_14=1
EM_BACK_RETICLE_15=1
EM_BACK_RETICLE_16=1
EM_BACK_RETICLE_17=1
EM_BACK_RETICLE_18=1
EM_BACK_RETICLE_19=1
EM_BACK_RETICLE_20=1
EM_BACK_ROMANIA=1
EM_BACK_ROXANN=1
EM_BACK_RUSSIA=1
EM_BACK_RWANDA=1
EM_BACK_SAINT_KITTS_NEVIS=1
EM_BACK_SAINT_LUCIA=1
EM_BACK_SAMOA=1
EM_BACK_SAN_MARINO=1
EM_BACK_SAO_TOME_PRINCIPE=1
EM_BACK_SAUDI_ARABIA=1
EM_BACK_SCOTLAND=1
EM_BACK_SEASONPASS=1
EM_BACK_SENEGAL=1
EM_BACK_SERBIA=1
EM_BACK_SEYCHELLES=1
EM_BACK_SIERRA_LEONE=1
EM_BACK_SINGAPORE=1
EM_BACK_SLOVAKIA=1
EM_BACK_SLOVENIA=1
EM_BACK_SOLOMON_ISLANDS=1
EM_BACK_SOMALIA=1
EM_BACK_SOUTH_AFRICA=1
EM_BACK_SOUTH_KOREA=1
EM_BACK_SOUTH_SUDAN=1
EM_BACK_SPAIN=1
EM_BACK_SRI_LANKA=1
EM_BACK_ST_VINCENT_GRENADINES=1
EM_BACK_SUDAN=1
EM_BACK_SURINAME=1
EM_BACK_SWAZILAND=1
EM_BACK_SWEDEN=1
EM_BACK_SWITZERLAND=1
EM_BACK_SYRIA=1
EM_BACK_TAJIKISTAN=1
EM_BACK_TANZANIA=1
EM_BACK_THAILAND=1
EM_BACK_TIMOR_LESTE=1
EM_BACK_TOGO=1
EM_BACK_TONGA=1
EM_BACK_TRINIDAD_TOBAGO=1
EM_BACK_TUNISIA=1
EM_BACK_TURKEY=1
EM_BACK_TURKMENISTAN=1
EM_BACK_TUVALU=1
EM_BACK_UAE=1
EM_BACK_UGANDA=1
EM_BACK_UKRAINE=1
EM_BACK_UNITED_KINGDOM=1
EM_BACK_UNITED_STATES=1
EM_BACK_URUGUAY=1
EM_BACK_UZBEKISTAN=1
EM_BACK_VANUATU=1
EM_BACK_VENEZUELA=1
EM_BACK_VIETNAM=1
EM_BACK_W115=1
EM_BACK_WALES=1
EM_BACK_YEMEN=1
EM_BACK_ZAMBIA=1
EM_BACK_ZIMBABWE=1
EM_BACK_ZULU=1
EM_BG_DEFAULT=1
]==]

IX.EMBLEM_CARD_CHALLENGE_INFO = [==[
EM_BACK_CH_126_KILLSTREAK_AI_TANK_DROP=killstreak|kills|50|3
EM_BACK_CH_126_KILLSTREAK_AUTO_TURRET=killstreak|kills|50|3
EM_BACK_CH_126_KILLSTREAK_DOGS=killstreak|kills|50|3
EM_BACK_CH_126_KILLSTREAK_M32=killstreak|kills|50|3
EM_BACK_CH_126_KILLSTREAK_MINIGUN=killstreak|kills|50|3
EM_BACK_CH_126_KILLSTREAK_RCBOMB=killstreak|kills|50|3
EM_BACK_CH_130_KILLSTREAK_HELICOPTER_COMLINK=killstreak|kills|50|3
EM_BACK_CH_130_KILLSTREAK_HELICOPTER_GUARD=killstreak|kills|50|3
EM_BACK_CH_130_KILLSTREAK_HELICOPTER_PLAYER_GUNNER=killstreak|kills|50|3
EM_BACK_CH_130_KILLSTREAK_MISSILE_DRONE=killstreak|kills|50|3
EM_BACK_CH_130_KILLSTREAK_MISSILE_SWARM=killstreak|kills|50|3
EM_BACK_CH_130_KILLSTREAK_PLANEMORTAR=killstreak|kills|50|3
EM_BACK_CH_130_KILLSTREAK_QRDRONE=killstreak|kills|50|3
EM_BACK_CH_130_KILLSTREAK_REMOTE_MISSILE=killstreak|kills|50|3
EM_BACK_CH_130_KILLSTREAK_REMOTE_MORTAR=killstreak|kills|50|3
EM_BACK_CH_130_KILLSTREAK_STRAFERUN=killstreak|kills|50|3
EM_BACK_CH_199=global|primary_mastery|5|0
EM_BACK_CH_200=global|secondary_mastery|3|0
EM_BACK_CH_201=global|weapons_mastery|2|0
EM_BACK_CH_266_REFLEX=attachment|challenges|10|0
EM_BACK_CH_277_ACOG=attachment|challenges|10|0
EM_BACK_CH_288_HOLO=attachment|challenges|10|0
EM_BACK_CH_299_DUALOPTIC=attachment|challenges|10|0
EM_BACK_CH_304_IR=attachment|kills|500|4
EM_BACK_CH_304_IS=attachment|kills|500|4
EM_BACK_CH_304_MMS=attachment|kills|500|4
EM_BACK_CH_304_RANGEFINDER=attachment|kills|500|4
EM_BACK_CH_304_SWAYREDUC=attachment|kills|500|4
EM_BACK_CH_304_VZOOM=attachment|kills|500|4
EM_BACK_CH_309_DW=attachment|kills|500|4
EM_BACK_CH_309_EXTBARREL=attachment|kills|500|4
EM_BACK_CH_309_EXTCLIP=attachment|kills|500|4
EM_BACK_CH_309_RF=attachment|kills|500|4
EM_BACK_CH_309_SILENCER=attachment|kills|500|4
EM_BACK_CH_309_STEADYAIM=attachment|kills|500|4
EM_BACK_CH_314_FASTADS=attachment|kills|500|4
EM_BACK_CH_314_GRIP=attachment|kills|500|4
EM_BACK_CH_314_STALKER=attachment|kills|500|4
EM_BACK_CH_319_WEAPON_GRENADELAUNCHER=weapon_grenadelauncher|kills|300|4
EM_BACK_CH_324_BOUNCINGBETTY=weapon_grenade|kills|300|4
EM_BACK_CH_324_CLAYMORE=weapon_grenade|kills|300|4
EM_BACK_CH_324_FRAG_GRENADE=weapon_grenade|kills|300|4
EM_BACK_CH_324_HATCHET=weapon_grenade|kills|300|4
EM_BACK_CH_324_SATCHEL_CHARGE=weapon_grenade|kills|300|4
EM_BACK_CH_324_STICKY_GRENADE=weapon_grenade|kills|300|4
EM_BACK_CH_329_SF=attachment|kills|300|4
EM_BACK_CH_334=global|kill_enemy_through_wall_with_fmj|300|4
EM_BACK_CH_339=global|reload_then_kill_dualclip|300|4
EM_BACK_CH_344=global|kill_enemy_with_tacknife|100|4
EM_BACK_CH_349=global|kill_shocked_enemy|300|4
EM_BACK_CH_354=global|destroy_equipment_with_emp_grenade|300|4
EM_BACK_CH_359=global|kill_concussed_enemy|300|4
EM_BACK_CH_364=global|kill_flashed_enemy|300|4
EM_BACK_CH_369=global|capture_objective_in_smoke|100|4
EM_BACK_CH_374=global|kill_after_tac_insert|100|4
EM_BACK_CH_379=global|kill_enemy_revealed_by_sensor|300|4
EM_BACK_CH_384=global|destroy_explosive_with_trophy|100|4
EM_BACK_CH_389=global|hack_enemy_target|300|4
EM_BACK_CH_394=global|perk_flak_survive|100|4
EM_BACK_CH_399=global|perk_gpsjammer_immune_kills|100|4
EM_BACK_CH_404=global|perk_nottargetedbyairsupport_destroy_aircraft|200|4
EM_BACK_CH_409=global|perk_earnmoremomentum_earn_streak|200|4
EM_BACK_CH_414=global|perk_movefaster_kills|500|4
EM_BACK_CH_419=global|perk_noname_kills|500|4
EM_BACK_CH_424=global|perk_immune_cuav_kills|100|4
EM_BACK_CH_429=global|perk_scavenger_kills_after_resupply|250|4
EM_BACK_CH_434=global|perk_fastweaponswitch_kill_after_swap|100|4
EM_BACK_CH_439=global|perk_bulletflinch_kills|100|4
EM_BACK_CH_444=global|perk_hacker_destroy|250|4
EM_BACK_CH_449=global|perk_quieter_kills|500|4
EM_BACK_CH_454=global|perk_longersprint|200|4
EM_BACK_CH_459=global|perk_protection_stun_kills|100|4
EM_BACK_CH_464=global|perk_fastmantle_kills|100|4
EM_BACK_CH_469=global|perk_loudenemies_kills|500|4
EM_BACK_CH_474_BONUSCARD_PRIMARY_GUNFIGHTER=bonuscard|kills|500|4
EM_BACK_CH_479_BONUSCARD_SECONDARY_GUNFIGHTER=bonuscard|kills|500|4
EM_BACK_CH_484_BONUSCARD_OVERKILL=bonuscard|kills|500|4
EM_BACK_CH_489_BONUSCARD_DANGER_CLOSE=bonuscard|kills|100|4
EM_BACK_CH_494_BONUSCARD_TWO_TACTICALS=bonuscard|kills|500|4
EM_BACK_CH_499_BONUSCARD_PERK_1_GREED=bonuscard|kills|500|4
EM_BACK_CH_504_BONUSCARD_PERK_2_GREED=bonuscard|kills|500|4
EM_BACK_CH_509_BONUSCARD_PERK_3_GREED=bonuscard|kills|500|4
EM_BACK_CH_514=global|kill_enemy_through_wall|50|2
EM_BACK_CH_517=global|kill_prone_enemy|50|2
EM_BACK_CH_520=global|kill_enemy_while_prone|50|2
EM_BACK_CH_523=global|kill_enemy_while_crouched|50|2
EM_BACK_CH_535=global|boot_camp_graduate|23|0
EM_BACK_CH_538=global|medal_killstreak_5|30|2
EM_BACK_CH_541=global|medal_killstreak_10|15|2
EM_BACK_CH_544=global|medal_killstreak_15|5|2
EM_BACK_CH_547=global|medal_killstreak_20|3|2
EM_BACK_CH_549=global|medal_killstreak_30|1|0
EM_BACK_CH_552=global|medal_multikill_2|20|2
EM_BACK_CH_555=global|medal_multikill_3|20|2
EM_BACK_CH_559=global|medal_multikill_7|1|0
EM_BACK_CH_560=global|medal_multikill_8|1|0
EM_BACK_CH_561=global|medal_multikill_more_than_8|1|0
EM_BACK_CH_564=global|medal_uninterrupted_obit_feed_kills|10|2
EM_BACK_CH_565=global|master_killer|29|0
EM_BACK_CH_568=global|medal_kill_enemy_with_their_weapon|25|2
EM_BACK_CH_571=global|medal_stop_enemy_killstreak|25|2
EM_BACK_CH_574=global|medal_kill_enemy_after_death|25|2
EM_BACK_CH_577=global|medal_backstabber_kill|25|2
EM_BACK_CH_580=global|medal_revenge_kill|25|2
EM_BACK_CH_583=global|medal_stick_explosive_kill|25|2
EM_BACK_CH_592=global|master_of_humiliation|26|0
EM_BACK_CH_595=global|kill_with_cooked_grenade|50|2
EM_BACK_CH_608=global|kill_with_tossed_back_lethal|25|2
EM_BACK_CH_611=global|get_final_kill|25|2
EM_BACK_CH_615=global|kill_enemy_withcar|25|2
EM_BACK_CH_627=global|precision_master|21|0
EM_BACK_CH_632=global|lifetime_career_score|1500000|4
EM_BACK_CH_637=global|wins|500|4
EM_BACK_CH_642=global|top3any|250|4
EM_BACK_CH_647=global|lifetime_career_score_HC|100000|4
EM_BACK_CH_653=global|wins_HC|250|4
EM_BACK_CH_657=global|top3any_HC|250|4
EM_BACK_CH_662=global|lifetime_career_score_MULTITEAM|100000|4
EM_BACK_CH_667=global|wins_MULTITEAM|250|4
EM_BACK_CH_672=global|top3any_MULTITEAM|250|4
EM_BACK_CH_673=global|complete_all_career_ops|45|0
EM_BACK_CH_678=global|kills|10000|4
EM_BACK_CH_683=global|headshots|1000|4
EM_BACK_CH_688_KILLSTREAK=group|kills|1000|4
EM_BACK_CH_688_WEAPON_ASSAULT=group|kills|1000|4
EM_BACK_CH_688_WEAPON_CQB=group|kills|1000|4
EM_BACK_CH_688_WEAPON_LMG=group|kills|1000|4
EM_BACK_CH_688_WEAPON_PISTOL=group|kills|1000|4
EM_BACK_CH_688_WEAPON_SMG=group|kills|1000|4
EM_BACK_CH_688_WEAPON_SNIPER=group|kills|1000|4
EM_BACK_CH_693=global|assist_score_killstreak|10000|4
EM_BACK_CH_700=global|kill_crossbow_stackfire|500|4
EM_BACK_CH_770_CONF=gamemode|SCORE|50000|2
EM_BACK_CH_770_CTF=gamemode|SCORE|50000|2
EM_BACK_CH_770_DEM=gamemode|SCORE|50000|2
EM_BACK_CH_770_DM=gamemode|SCORE|50000|2
EM_BACK_CH_770_DOM=gamemode|SCORE|50000|2
EM_BACK_CH_770_HQ=gamemode|SCORE|50000|2
EM_BACK_CH_770_SD=gamemode|SCORE|50000|2
EM_BACK_CH_770_TDM=gamemode|SCORE|50000|2
EM_BACK_CH_773_CONF=gamemode|TOP3|50|2
EM_BACK_CH_773_CTF=gamemode|TOP3|50|2
EM_BACK_CH_773_DEM=gamemode|TOP3|50|2
EM_BACK_CH_773_DM=gamemode|TOP3|50|2
EM_BACK_CH_773_DOM=gamemode|TOP3|50|2
EM_BACK_CH_773_GUN=gamemode|TOP3|50|2
EM_BACK_CH_773_HQ=gamemode|TOP3|50|2
EM_BACK_CH_773_KOTH=gamemode|TOP3|50|2
EM_BACK_CH_773_OIC=gamemode|TOP3|50|2
EM_BACK_CH_773_SAS=gamemode|TOP3|50|2
EM_BACK_CH_773_SD=gamemode|TOP3|50|2
EM_BACK_CH_773_SHRP=gamemode|TOP3|50|2
EM_BACK_CH_773_TDM=gamemode|TOP3|50|2
EM_BACK_CH_776_DM=gamemode|TOPPLAYER|50|2
EM_BACK_CH_779_CONF=gamemode|WINS|50|2
EM_BACK_CH_779_CTF=gamemode|WINS|50|2
EM_BACK_CH_779_DEM=gamemode|WINS|50|2
EM_BACK_CH_779_DM=gamemode|WINS|50|2
EM_BACK_CH_779_DOM=gamemode|WINS|50|2
EM_BACK_CH_779_GUN=gamemode|WINS|50|2
EM_BACK_CH_779_HQ=gamemode|WINS|50|2
EM_BACK_CH_779_KOTH=gamemode|WINS|50|2
EM_BACK_CH_779_OIC=gamemode|WINS|50|2
EM_BACK_CH_779_SAS=gamemode|WINS|50|2
EM_BACK_CH_779_SD=gamemode|WINS|50|2
EM_BACK_CH_779_SHRP=gamemode|WINS|50|2
EM_BACK_CH_779_TDM=gamemode|WINS|50|2
EM_BACK_CH_782_DEM=gamemode|DESTRUCTIONS|50|2
EM_BACK_CH_782_SD=gamemode|DESTRUCTIONS|50|2
EM_BACK_CH_785_CTF=gamemode|CAPTURES|100|2
EM_BACK_CH_785_DOM=gamemode|CAPTURES|100|2
EM_BACK_CH_785_HQ=gamemode|CAPTURES|100|2
EM_BACK_CH_788_CTF=gamemode|RETURNS|100|2
EM_BACK_CH_791_CTF=gamemode|OFFENDS|200|2
EM_BACK_CH_791_DEM=gamemode|OFFENDS|200|2
EM_BACK_CH_791_DOM=gamemode|OFFENDS|200|2
EM_BACK_CH_791_HQ=gamemode|OFFENDS|200|2
EM_BACK_CH_794_CTF=gamemode|DEFENDS|200|2
EM_BACK_CH_794_DEM=gamemode|DEFENDS|200|2
EM_BACK_CH_794_DOM=gamemode|DEFENDS|200|2
EM_BACK_CH_794_HQ=gamemode|DEFENDS|200|2
EM_BACK_CH_797_DEM=gamemode|DEFUSES|50|2
EM_BACK_CH_797_SD=gamemode|DEFUSES|50|2
EM_BACK_CH_803=global|kill_while_uav_active|100|2
EM_BACK_CH_806=global|kill_while_damaging_with_microwave_turret|100|2
EM_BACK_CH_809=global|kill_while_cuav_active|100|2
EM_BACK_CH_812=global|kill_while_satellite_active|100|2
EM_BACK_CH_815=global|kill_while_emp_active|100|2
EM_BACK_CH_819=global|assist_score_uav|5000|3
EM_BACK_CH_823=global|assist_score_microwave_turret|500|3
EM_BACK_CH_827=global|assist_score_cuav|5000|3
EM_BACK_CH_831=global|assist_score_emp|2500|3
EM_BACK_CH_835=global|assist_score_satellite|2500|3
EM_BACK_CH_859_DM=gamemode|killstreak_30|1|0
EM_BACK_CH_868_CTF=gamemode|kill_flag_carrier|50|2
EM_BACK_CH_871_CTF=gamemode|defend_flag_carrier|50|2
EM_BACK_CH_880_DOM=gamemode|control_3_points_3_minutes|1|0
EM_BACK_CH_904=global|destroy_turret|50|3
EM_BACK_CH_908=global|destroy_aircraft|75|3
EM_BACK_CH_940_TDM=gamemode|challenges|11|0
EM_BACK_CH_941_DM=gamemode|challenges|8|0
EM_BACK_CH_942_DOM=gamemode|challenges|13|0
EM_BACK_CH_943_SD=gamemode|challenges|12|0
EM_BACK_CH_944_DEM=gamemode|challenges|11|0
EM_BACK_CH_945_CTF=gamemode|challenges|10|0
EM_BACK_CH_946_HQ=gamemode|challenges|7|0
EM_BACK_CH_947_KOTH=gamemode|challenges|6|0
EM_BACK_CH_948_CONF=gamemode|challenges|3|0
EM_BACK_CH_949_SHRP=gamemode|challenges|2|0
EM_BACK_CH_950_SAS=gamemode|challenges|2|0
EM_BACK_CH_951_OIC=gamemode|challenges|2|0
EM_BACK_CH_952_GUN=gamemode|challenges|2|0
EM_BACK_DRAGONFIRE=global|digital_unlock|0|0
EM_BACK_ELITE_FOUNDER=global|digital_unlock|0|0
EM_BACK_ELITE_MEMBER=global|digital_unlock|0|0
EM_BACK_EXPERT_870MCS=|challenges|14|0
EM_BACK_EXPERT_AN94=|challenges|14|0
EM_BACK_EXPERT_AS50=|challenges|14|0
EM_BACK_EXPERT_BALLISTA=|challenges|14|0
EM_BACK_EXPERT_BERETTA93R=|challenges|14|0
EM_BACK_EXPERT_CROSSBOW=weapon_special|challenges|14|0
EM_BACK_EXPERT_DSR50=|challenges|14|0
EM_BACK_EXPERT_EVOSKORPION=|challenges|14|0
EM_BACK_EXPERT_FHJ18=weapon_launcher|challenges|14|0
EM_BACK_EXPERT_FIVESEVEN=|challenges|14|0
EM_BACK_EXPERT_FNP45=|challenges|14|0
EM_BACK_EXPERT_HAMR=|challenges|14|0
EM_BACK_EXPERT_HK416=|challenges|14|0
EM_BACK_EXPERT_INSAS=|challenges|14|0
EM_BACK_EXPERT_JUDGE=|challenges|14|0
EM_BACK_EXPERT_KARD=|challenges|14|0
EM_BACK_EXPERT_KNIFE_BALLISTIC=weapon_special|challenges|14|0
EM_BACK_EXPERT_KSG=|challenges|14|0
EM_BACK_EXPERT_LSAT=|challenges|14|0
EM_BACK_EXPERT_MK48=|challenges|14|0
EM_BACK_EXPERT_MP7=|challenges|14|0
EM_BACK_EXPERT_PDW57=|challenges|14|0
EM_BACK_EXPERT_PEACEKEEPER=weapon_smg|challenges|14|0
EM_BACK_EXPERT_QBB95=|challenges|14|0
EM_BACK_EXPERT_QCW05=|challenges|14|0
EM_BACK_EXPERT_RIOTSHIELD=weapon_special|challenges|14|0
EM_BACK_EXPERT_SA58=|challenges|14|0
EM_BACK_EXPERT_SAIGA12=|challenges|14|0
EM_BACK_EXPERT_SARITCH=|challenges|14|0
EM_BACK_EXPERT_SCAR=|challenges|14|0
EM_BACK_EXPERT_SIG556=|challenges|14|0
EM_BACK_EXPERT_SMAW=weapon_launcher|challenges|14|0
EM_BACK_EXPERT_SRM1216=|challenges|14|0
EM_BACK_EXPERT_SVU=|challenges|14|0
EM_BACK_EXPERT_TAR21=|challenges|14|0
EM_BACK_EXPERT_TYPE95=|challenges|14|0
EM_BACK_EXPERT_USRPG=weapon_launcher|challenges|14|0
EM_BACK_EXPERT_VECTOR=|challenges|14|0
EM_BACK_EXPERT_XM8=|challenges|14|0
EM_BACK_FRESH_START=global|lifetime_STATRESETCOUNT|1|0
EM_BACK_GHOST=global|digital_unlock|0|0
EM_BACK_MASTERY_870MCS=|mastery|15|0
EM_BACK_MASTERY_AN94=|mastery|15|0
EM_BACK_MASTERY_AS50=|mastery|15|0
EM_BACK_MASTERY_BALLISTA=|mastery|15|0
EM_BACK_MASTERY_BERETTA93R=|mastery|15|0
EM_BACK_MASTERY_CROSSBOW=|mastery|15|0
EM_BACK_MASTERY_DSR50=|mastery|15|0
EM_BACK_MASTERY_EVOSKORPION=|mastery|15|0
EM_BACK_MASTERY_FHJ18=|mastery|15|0
EM_BACK_MASTERY_FIVESEVEN=|mastery|15|0
EM_BACK_MASTERY_FNP45=|mastery|15|0
EM_BACK_MASTERY_HAMR=|mastery|15|0
EM_BACK_MASTERY_HK416=|mastery|15|0
EM_BACK_MASTERY_INSAS=|mastery|15|0
EM_BACK_MASTERY_JUDGE=|mastery|15|0
EM_BACK_MASTERY_KARD=|mastery|15|0
EM_BACK_MASTERY_KNIFE_BALLISTIC=|mastery|15|0
EM_BACK_MASTERY_KSG=|mastery|15|0
EM_BACK_MASTERY_LSAT=|mastery|15|0
EM_BACK_MASTERY_MK48=|mastery|15|0
EM_BACK_MASTERY_MP7=|mastery|15|0
EM_BACK_MASTERY_PDW57=|mastery|15|0
EM_BACK_MASTERY_PEACEKEEPER=|mastery|15|0
EM_BACK_MASTERY_QBB95=|mastery|15|0
EM_BACK_MASTERY_QCW05=|mastery|15|0
EM_BACK_MASTERY_RIOTSHIELD=|mastery|15|0
EM_BACK_MASTERY_SA58=|mastery|15|0
EM_BACK_MASTERY_SAIGA12=|mastery|15|0
EM_BACK_MASTERY_SARITCH=|mastery|15|0
EM_BACK_MASTERY_SCAR=|mastery|15|0
EM_BACK_MASTERY_SIG556=|mastery|15|0
EM_BACK_MASTERY_SMAW=|mastery|15|0
EM_BACK_MASTERY_SRM1216=|mastery|15|0
EM_BACK_MASTERY_SVU=|mastery|15|0
EM_BACK_MASTERY_TAR21=|mastery|15|0
EM_BACK_MASTERY_TYPE95=|mastery|15|0
EM_BACK_MASTERY_USRPG=|mastery|15|0
EM_BACK_MASTERY_VECTOR=|mastery|15|0
EM_BACK_MASTERY_XM8=|mastery|15|0
EM_BACK_MAXLEVEL_870MCS=|maxlevel|1|0
EM_BACK_MAXLEVEL_AN94=|maxlevel|1|0
EM_BACK_MAXLEVEL_AS50=|maxlevel|1|0
EM_BACK_MAXLEVEL_BALLISTA=|maxlevel|1|0
EM_BACK_MAXLEVEL_BERETTA93R=|maxlevel|1|0
EM_BACK_MAXLEVEL_CROSSBOW=|maxlevel|1|0
EM_BACK_MAXLEVEL_DSR50=|maxlevel|1|0
EM_BACK_MAXLEVEL_EVOSKORPION=|maxlevel|1|0
EM_BACK_MAXLEVEL_FHJ18=|maxlevel|1|0
EM_BACK_MAXLEVEL_FIVESEVEN=|maxlevel|1|0
EM_BACK_MAXLEVEL_FNP45=|maxlevel|1|0
EM_BACK_MAXLEVEL_HAMR=|maxlevel|1|0
EM_BACK_MAXLEVEL_HK416=|maxlevel|1|0
EM_BACK_MAXLEVEL_INSAS=|maxlevel|1|0
EM_BACK_MAXLEVEL_JUDGE=|maxlevel|1|0
EM_BACK_MAXLEVEL_KARD=|maxlevel|1|0
EM_BACK_MAXLEVEL_KNIFE_BALLISTIC=|maxlevel|1|0
EM_BACK_MAXLEVEL_KSG=|maxlevel|1|0
EM_BACK_MAXLEVEL_LSAT=|maxlevel|1|0
EM_BACK_MAXLEVEL_MK48=|maxlevel|1|0
EM_BACK_MAXLEVEL_MP7=|maxlevel|1|0
EM_BACK_MAXLEVEL_PDW57=|maxlevel|1|0
EM_BACK_MAXLEVEL_PEACEKEEPER=|maxlevel|1|0
EM_BACK_MAXLEVEL_QBB95=|maxlevel|1|0
EM_BACK_MAXLEVEL_QCW05=|maxlevel|1|0
EM_BACK_MAXLEVEL_RIOTSHIELD=|maxlevel|1|0
EM_BACK_MAXLEVEL_SA58=|maxlevel|1|0
EM_BACK_MAXLEVEL_SAIGA12=|maxlevel|1|0
EM_BACK_MAXLEVEL_SARITCH=|maxlevel|1|0
EM_BACK_MAXLEVEL_SCAR=|maxlevel|1|0
EM_BACK_MAXLEVEL_SIG556=|maxlevel|1|0
EM_BACK_MAXLEVEL_SMAW=|maxlevel|1|0
EM_BACK_MAXLEVEL_SRM1216=|maxlevel|1|0
EM_BACK_MAXLEVEL_SVU=|maxlevel|1|0
EM_BACK_MAXLEVEL_TAR21=|maxlevel|1|0
EM_BACK_MAXLEVEL_TYPE95=|maxlevel|1|0
EM_BACK_MAXLEVEL_USRPG=|maxlevel|1|0
EM_BACK_MAXLEVEL_VECTOR=|maxlevel|1|0
EM_BACK_MAXLEVEL_XM8=|maxlevel|1|0
EM_BACK_NUKETOWN_2025=global|digital_unlock|0|0
EM_BACK_NUKETOWN_Z=global|digital_unlock|0|0
EM_BACK_ROXANN=global|digital_unlock|0|0
EM_BACK_SEASONPASS=global|digital_unlock|0|0
]==]

IX.EMBLEM_CARD_TIERS = [==[
EM_BACK_CH_126_KILLSTREAK_AI_TANK_DROP=5 15 25 50
EM_BACK_CH_126_KILLSTREAK_AUTO_TURRET=5 15 25 50
EM_BACK_CH_126_KILLSTREAK_DOGS=5 15 25 50
EM_BACK_CH_126_KILLSTREAK_M32=5 15 25 50
EM_BACK_CH_126_KILLSTREAK_MINIGUN=5 15 25 50
EM_BACK_CH_126_KILLSTREAK_RCBOMB=5 15 25 50
EM_BACK_CH_130_KILLSTREAK_HELICOPTER_COMLINK=5 15 25 50
EM_BACK_CH_130_KILLSTREAK_HELICOPTER_GUARD=5 15 25 50
EM_BACK_CH_130_KILLSTREAK_HELICOPTER_PLAYER_GUNNER=5 15 25 50
EM_BACK_CH_130_KILLSTREAK_MISSILE_DRONE=5 15 25 50
EM_BACK_CH_130_KILLSTREAK_MISSILE_SWARM=5 15 25 50
EM_BACK_CH_130_KILLSTREAK_PLANEMORTAR=5 15 25 50
EM_BACK_CH_130_KILLSTREAK_QRDRONE=5 15 25 50
EM_BACK_CH_130_KILLSTREAK_REMOTE_MISSILE=5 15 25 50
EM_BACK_CH_130_KILLSTREAK_REMOTE_MORTAR=5 15 25 50
EM_BACK_CH_130_KILLSTREAK_STRAFERUN=5 15 25 50
EM_BACK_CH_199=5
EM_BACK_CH_200=3
EM_BACK_CH_201=2
EM_BACK_CH_266_REFLEX=10
EM_BACK_CH_277_ACOG=10
EM_BACK_CH_288_HOLO=10
EM_BACK_CH_299_DUALOPTIC=10
EM_BACK_CH_304_IR=50 100 200 300 500
EM_BACK_CH_304_IS=50 100 200 300 500
EM_BACK_CH_304_MMS=50 100 200 300 500
EM_BACK_CH_304_RANGEFINDER=50 100 200 300 500
EM_BACK_CH_304_SWAYREDUC=50 100 200 300 500
EM_BACK_CH_304_VZOOM=50 100 200 300 500
EM_BACK_CH_309_DW=50 100 200 300 500
EM_BACK_CH_309_EXTBARREL=50 100 200 300 500
EM_BACK_CH_309_EXTCLIP=50 100 200 300 500
EM_BACK_CH_309_RF=50 100 200 300 500
EM_BACK_CH_309_SILENCER=50 100 200 300 500
EM_BACK_CH_309_STEADYAIM=50 100 200 300 500
EM_BACK_CH_314_FASTADS=50 100 200 300 500
EM_BACK_CH_314_GRIP=50 100 200 300 500
EM_BACK_CH_314_STALKER=50 100 200 300 500
EM_BACK_CH_319_WEAPON_GRENADELAUNCHER=10 25 75 150 300
EM_BACK_CH_324_BOUNCINGBETTY=10 25 75 150 300
EM_BACK_CH_324_CLAYMORE=10 25 75 150 300
EM_BACK_CH_324_FRAG_GRENADE=10 25 75 150 300
EM_BACK_CH_324_HATCHET=10 25 75 150 300
EM_BACK_CH_324_SATCHEL_CHARGE=10 25 75 150 300
EM_BACK_CH_324_STICKY_GRENADE=10 25 75 150 300
EM_BACK_CH_329_SF=10 25 75 150 300
EM_BACK_CH_334=10 25 75 150 300
EM_BACK_CH_339=10 25 75 150 300
EM_BACK_CH_344=10 25 50 75 100
EM_BACK_CH_349=10 25 75 150 300
EM_BACK_CH_354=10 25 75 150 300
EM_BACK_CH_359=10 25 75 150 300
EM_BACK_CH_364=10 25 75 150 300
EM_BACK_CH_369=10 25 50 75 100
EM_BACK_CH_374=10 25 50 75 100
EM_BACK_CH_379=10 25 75 150 300
EM_BACK_CH_384=10 25 50 75 100
EM_BACK_CH_389=10 25 75 150 300
EM_BACK_CH_394=10 25 50 75 100
EM_BACK_CH_399=10 25 50 75 100
EM_BACK_CH_404=25 50 100 150 200
EM_BACK_CH_409=25 50 100 150 200
EM_BACK_CH_414=25 100 150 250 500
EM_BACK_CH_419=25 100 150 250 500
EM_BACK_CH_424=10 25 50 75 100
EM_BACK_CH_429=25 50 100 150 250
EM_BACK_CH_434=10 25 50 75 100
EM_BACK_CH_439=10 25 50 75 100
EM_BACK_CH_444=25 50 100 150 250
EM_BACK_CH_449=25 100 150 250 500
EM_BACK_CH_454=25 50 100 150 200
EM_BACK_CH_459=10 25 50 75 100
EM_BACK_CH_464=10 25 50 75 100
EM_BACK_CH_469=50 100 150 250 500
EM_BACK_CH_474_BONUSCARD_PRIMARY_GUNFIGHTER=50 100 150 250 500
EM_BACK_CH_479_BONUSCARD_SECONDARY_GUNFIGHTER=50 100 150 250 500
EM_BACK_CH_484_BONUSCARD_OVERKILL=50 100 150 250 500
EM_BACK_CH_489_BONUSCARD_DANGER_CLOSE=10 25 50 75 100
EM_BACK_CH_494_BONUSCARD_TWO_TACTICALS=50 100 150 250 500
EM_BACK_CH_499_BONUSCARD_PERK_1_GREED=50 100 150 250 500
EM_BACK_CH_504_BONUSCARD_PERK_2_GREED=50 100 150 250 500
EM_BACK_CH_509_BONUSCARD_PERK_3_GREED=50 100 150 250 500
EM_BACK_CH_514=10 25 50
EM_BACK_CH_517=10 25 50
EM_BACK_CH_520=10 25 50
EM_BACK_CH_523=10 25 50
EM_BACK_CH_535=23
EM_BACK_CH_538=10 20 30
EM_BACK_CH_541=5 10 15
EM_BACK_CH_544=3 5
EM_BACK_CH_547=2 3
EM_BACK_CH_549=1
EM_BACK_CH_552=2 10 20
EM_BACK_CH_555=2 10 20
EM_BACK_CH_559=1
EM_BACK_CH_560=1
EM_BACK_CH_561=1
EM_BACK_CH_564=2 5 10
EM_BACK_CH_565=29
EM_BACK_CH_568=5 10 25
EM_BACK_CH_571=5 10 25
EM_BACK_CH_574=5 10 25
EM_BACK_CH_577=5 10 25
EM_BACK_CH_580=5 10 25
EM_BACK_CH_583=5 10 25
EM_BACK_CH_592=26
EM_BACK_CH_595=10 25 50
EM_BACK_CH_608=5 10 25
EM_BACK_CH_611=5 10 25
EM_BACK_CH_615=5 10 25
EM_BACK_CH_627=21
EM_BACK_CH_632=250000 500000 750000 1000000 1500000
EM_BACK_CH_637=50 100 150 250 500
EM_BACK_CH_642=25 50 100 150 250
EM_BACK_CH_647=10000 30000 50000 75000 100000
EM_BACK_CH_653=25 50 100 150 250
EM_BACK_CH_657=25 50 100 150 250
EM_BACK_CH_662=10000 30000 50000 75000 100000
EM_BACK_CH_667=25 50 100 150 250
EM_BACK_CH_672=25 50 100 150 250
EM_BACK_CH_673=45
EM_BACK_CH_678=500 1000 2500 5000 10000
EM_BACK_CH_683=100 250 500 750 1000
EM_BACK_CH_688_KILLSTREAK=100 250 500 750 1000
EM_BACK_CH_688_WEAPON_ASSAULT=100 250 500 750 1000
EM_BACK_CH_688_WEAPON_CQB=100 250 500 750 1000
EM_BACK_CH_688_WEAPON_LMG=100 250 500 750 1000
EM_BACK_CH_688_WEAPON_PISTOL=100 250 500 750 1000
EM_BACK_CH_688_WEAPON_SMG=100 250 500 750 1000
EM_BACK_CH_688_WEAPON_SNIPER=100 250 500 750 1000
EM_BACK_CH_693=1500 2500 5000 7500 10000
EM_BACK_CH_700=50 100 200 300 500
EM_BACK_CH_770_CONF=5000 25000 50000
EM_BACK_CH_770_CTF=5000 25000 50000
EM_BACK_CH_770_DEM=5000 25000 50000
EM_BACK_CH_770_DM=5000 25000 50000
EM_BACK_CH_770_DOM=5000 25000 50000
EM_BACK_CH_770_HQ=5000 25000 50000
EM_BACK_CH_770_SD=5000 25000 50000
EM_BACK_CH_770_TDM=5000 25000 50000
EM_BACK_CH_773_CONF=5 25 50
EM_BACK_CH_773_CTF=5 25 50
EM_BACK_CH_773_DEM=5 25 50
EM_BACK_CH_773_DM=5 25 50
EM_BACK_CH_773_DOM=5 25 50
EM_BACK_CH_773_GUN=5 25 50
EM_BACK_CH_773_HQ=5 25 50
EM_BACK_CH_773_KOTH=5 25 50
EM_BACK_CH_773_OIC=5 25 50
EM_BACK_CH_773_SAS=5 25 50
EM_BACK_CH_773_SD=5 25 50
EM_BACK_CH_773_SHRP=5 25 50
EM_BACK_CH_773_TDM=5 25 50
EM_BACK_CH_776_DM=5 25 50
EM_BACK_CH_779_CONF=5 25 50
EM_BACK_CH_779_CTF=5 25 50
EM_BACK_CH_779_DEM=5 25 50
EM_BACK_CH_779_DM=5 25 50
EM_BACK_CH_779_DOM=5 25 50
EM_BACK_CH_779_GUN=5 25 50
EM_BACK_CH_779_HQ=5 25 50
EM_BACK_CH_779_KOTH=5 25 50
EM_BACK_CH_779_OIC=5 25 50
EM_BACK_CH_779_SAS=5 25 50
EM_BACK_CH_779_SD=5 25 50
EM_BACK_CH_779_SHRP=5 25 50
EM_BACK_CH_779_TDM=5 25 50
EM_BACK_CH_782_DEM=10 25 50
EM_BACK_CH_782_SD=10 25 50
EM_BACK_CH_785_CTF=20 50 100
EM_BACK_CH_785_DOM=20 50 100
EM_BACK_CH_785_HQ=20 50 100
EM_BACK_CH_788_CTF=25 50 100
EM_BACK_CH_791_CTF=50 100 200
EM_BACK_CH_791_DEM=50 100 200
EM_BACK_CH_791_DOM=50 100 200
EM_BACK_CH_791_HQ=50 100 200
EM_BACK_CH_794_CTF=50 100 200
EM_BACK_CH_794_DEM=50 100 200
EM_BACK_CH_794_DOM=50 100 200
EM_BACK_CH_794_HQ=50 100 200
EM_BACK_CH_797_DEM=10 25 50
EM_BACK_CH_797_SD=10 25 50
EM_BACK_CH_803=25 50 100
EM_BACK_CH_806=25 50 100
EM_BACK_CH_809=25 50 100
EM_BACK_CH_812=25 50 100
EM_BACK_CH_815=25 50 100
EM_BACK_CH_819=1000 1500 2500 5000
EM_BACK_CH_823=100 200 350 500
EM_BACK_CH_827=1000 1500 2500 5000
EM_BACK_CH_831=500 1000 1500 2500
EM_BACK_CH_835=500 1000 1500 2500
EM_BACK_CH_859_DM=1
EM_BACK_CH_868_CTF=10 25 50
EM_BACK_CH_871_CTF=10 25 50
EM_BACK_CH_880_DOM=1
EM_BACK_CH_904=5 15 25 50
EM_BACK_CH_908=5 15 30 75
EM_BACK_CH_940_TDM=10 11 12 13 2 3 6 7 8
EM_BACK_CH_941_DM=10 11 12 13 2 3 6 7 8
EM_BACK_CH_942_DOM=10 11 12 13 2 3 6 7 8
EM_BACK_CH_943_SD=10 11 12 13 2 3 6 7 8
EM_BACK_CH_944_DEM=10 11 12 13 2 3 6 7 8
EM_BACK_CH_945_CTF=10 11 12 13 2 3 6 7 8
EM_BACK_CH_946_HQ=10 11 12 13 2 3 6 7 8
EM_BACK_CH_947_KOTH=10 11 12 13 2 3 6 7 8
EM_BACK_CH_948_CONF=10 11 12 13 2 3 6 7 8
EM_BACK_CH_949_SHRP=10 11 12 13 2 3 6 7 8
EM_BACK_CH_950_SAS=10 11 12 13 2 3 6 7 8
EM_BACK_CH_951_OIC=10 11 12 13 2 3 6 7 8
EM_BACK_CH_952_GUN=10 11 12 13 2 3 6 7 8
EM_BACK_DRAGONFIRE=0
EM_BACK_ELITE_FOUNDER=0
EM_BACK_ELITE_MEMBER=0
EM_BACK_EXPERT_CROSSBOW=14
EM_BACK_EXPERT_FHJ18=14
EM_BACK_EXPERT_KNIFE_BALLISTIC=14
EM_BACK_EXPERT_PEACEKEEPER=14
EM_BACK_EXPERT_RIOTSHIELD=14
EM_BACK_EXPERT_SMAW=14
EM_BACK_EXPERT_USRPG=14
EM_BACK_FRESH_START=1
EM_BACK_GHOST=0
EM_BACK_NUKETOWN_2025=0
EM_BACK_NUKETOWN_Z=0
EM_BACK_ROXANN=0
EM_BACK_SEASONPASS=0
]==]

IX.EMBLEM_GAMETYPE_NAMES = [==[
conf=MPUI_CONF
ctf=MPUI_CAPTURE_THE_FLAG
dem=MPUI_DEMOLITION
dm=MPUI_DEATHMATCH
dom=MPUI_DOMINATION
gun=MPUI_GUN
hq=MPUI_HEADQUARTERS
koth=MPUI_KOTH
oic=MPUI_OIC
oneflag=MPUI_ONE_FLAG
sas=MPUI_SAS
sd=MPUI_SEARCH_AND_DESTROY_CLASSIC
shrp=MPUI_SHRP
tdm=MPUI_TEAM_DEATHMATCH
]==]

IX.EMBLEM_CARD_CHALLENGES = [==[
EM_BACK_CH_126_KILLSTREAK_AI_TANK_DROP=CHALLENGE_KILLSTREAK_KILLS_DESC|50
EM_BACK_CH_126_KILLSTREAK_AUTO_TURRET=CHALLENGE_KILLSTREAK_KILLS_DESC|50
EM_BACK_CH_126_KILLSTREAK_DOGS=CHALLENGE_KILLSTREAK_KILLS_DESC|50
EM_BACK_CH_126_KILLSTREAK_M32=CHALLENGE_KILLSTREAK_KILLS_DESC|50
EM_BACK_CH_126_KILLSTREAK_MINIGUN=CHALLENGE_KILLSTREAK_KILLS_DESC|50
EM_BACK_CH_126_KILLSTREAK_RCBOMB=CHALLENGE_KILLSTREAK_KILLS_DESC|50
EM_BACK_CH_130_KILLSTREAK_HELICOPTER_COMLINK=CHALLENGE_KILLSTREAK_KILLS_DESC|50
EM_BACK_CH_130_KILLSTREAK_HELICOPTER_GUARD=CHALLENGE_KILLSTREAK_KILLS_DESC|50
EM_BACK_CH_130_KILLSTREAK_HELICOPTER_PLAYER_GUNNER=CHALLENGE_KILLSTREAK_KILLS_DESC|50
EM_BACK_CH_130_KILLSTREAK_MISSILE_DRONE=CHALLENGE_KILLSTREAK_KILLS_DESC|50
EM_BACK_CH_130_KILLSTREAK_MISSILE_SWARM=CHALLENGE_KILLSTREAK_KILLS_DESC|50
EM_BACK_CH_130_KILLSTREAK_PLANEMORTAR=CHALLENGE_KILLSTREAK_KILLS_DESC|50
EM_BACK_CH_130_KILLSTREAK_QRDRONE=CHALLENGE_KILLSTREAK_KILLS_DESC|50
EM_BACK_CH_130_KILLSTREAK_REMOTE_MISSILE=CHALLENGE_KILLSTREAK_KILLS_DESC|50
EM_BACK_CH_130_KILLSTREAK_REMOTE_MORTAR=CHALLENGE_KILLSTREAK_KILLS_DESC|50
EM_BACK_CH_130_KILLSTREAK_STRAFERUN=CHALLENGE_KILLSTREAK_KILLS_DESC|50
EM_BACK_CH_199=CHALLENGE_PRIMARY_MASTERY_DESC|5
EM_BACK_CH_200=CHALLENGE_SECONDARY_MASTERY_DESC|3
EM_BACK_CH_201=CHALLENGE_WEAPONS_MASTERY_DESC|2
EM_BACK_CH_266_REFLEX=CHALLENGE_OPTIC_MASTERY_DESC|10
EM_BACK_CH_277_ACOG=CHALLENGE_OPTIC_MASTERY_DESC|10
EM_BACK_CH_288_HOLO=CHALLENGE_OPTIC_MASTERY_DESC|10
EM_BACK_CH_299_DUALOPTIC=CHALLENGE_OPTIC_MASTERY_DESC|10
EM_BACK_CH_304_IR=CHALLENGE_SPECIALIZED_OPTICS_KILLS_DESC|500
EM_BACK_CH_304_IS=CHALLENGE_SPECIALIZED_OPTICS_KILLS_DESC|500
EM_BACK_CH_304_MMS=CHALLENGE_SPECIALIZED_OPTICS_KILLS_DESC|500
EM_BACK_CH_304_RANGEFINDER=CHALLENGE_SPECIALIZED_OPTICS_KILLS_DESC|500
EM_BACK_CH_304_SWAYREDUC=CHALLENGE_SPECIALIZED_OPTICS_KILLS_DESC|500
EM_BACK_CH_304_VZOOM=CHALLENGE_SPECIALIZED_OPTICS_KILLS_DESC|500
EM_BACK_CH_309_DW=CHALLENGE_COMBAT_EFFICENCY_KILLS_DESC|500
EM_BACK_CH_309_EXTBARREL=CHALLENGE_COMBAT_EFFICENCY_KILLS_DESC|500
EM_BACK_CH_309_EXTCLIP=CHALLENGE_COMBAT_EFFICENCY_KILLS_DESC|500
EM_BACK_CH_309_RF=CHALLENGE_COMBAT_EFFICENCY_KILLS_DESC|500
EM_BACK_CH_309_SILENCER=CHALLENGE_COMBAT_EFFICENCY_KILLS_DESC|500
EM_BACK_CH_309_STEADYAIM=CHALLENGE_COMBAT_EFFICENCY_KILLS_DESC|500
EM_BACK_CH_314_FASTADS=CHALLENGE_COMBAT_EFFICENCY_KILLS_ADS_DESC|500
EM_BACK_CH_314_GRIP=CHALLENGE_COMBAT_EFFICENCY_KILLS_ADS_DESC|500
EM_BACK_CH_314_STALKER=CHALLENGE_COMBAT_EFFICENCY_KILLS_ADS_DESC|500
EM_BACK_CH_319_WEAPON_GRENADELAUNCHER=CHALLENGE_COMBAT_EFFICENCY_WEAPON_KILLS_DESC|300
EM_BACK_CH_324_BOUNCINGBETTY=CHALLENGE_EQUIPMENT_WEAPON_KILLS_DESC|300
EM_BACK_CH_324_CLAYMORE=CHALLENGE_EQUIPMENT_WEAPON_KILLS_DESC|300
EM_BACK_CH_324_FRAG_GRENADE=CHALLENGE_EQUIPMENT_WEAPON_KILLS_DESC|300
EM_BACK_CH_324_HATCHET=CHALLENGE_EQUIPMENT_WEAPON_KILLS_DESC|300
EM_BACK_CH_324_SATCHEL_CHARGE=CHALLENGE_EQUIPMENT_WEAPON_KILLS_DESC|300
EM_BACK_CH_324_STICKY_GRENADE=CHALLENGE_EQUIPMENT_WEAPON_KILLS_DESC|300
EM_BACK_CH_329_SF=CHALLENGE_SELECT_FIRE_KILLS_DESC|300
EM_BACK_CH_334=CHALLENGE_KILL_ENEMY_THROUGH_WALL_WITH_FMJ_DESC|300
EM_BACK_CH_339=CHALLENGE_RELOAD_THEN_KILL_DUALCLIP_DESC|300
EM_BACK_CH_344=CHALLENGE_KILL_ENEMY_WITH_TACKNIFE_DESC|100
EM_BACK_CH_349=CHALLENGE_EQUIPMENT_SHOCK_CHARGE_DESC|300
EM_BACK_CH_354=CHALLENGE_EQUIPMENT_EMP_DESC|300
EM_BACK_CH_359=CHALLENGE_EQUIPMENT_CONCUSSION_DESC|300
EM_BACK_CH_364=CHALLENGE_EQUIPMENT_FLASH_DESC|300
EM_BACK_CH_369=CHALLENGE_EQUIPMENT_SMOKE_DESC|100
EM_BACK_CH_374=CHALLENGE_EQUIPMENT_TAC_DESC|100
EM_BACK_CH_379=CHALLENGE_EQUIPMENT_SENSOR_DESC|300
EM_BACK_CH_384=CHALLENGE_EQUIPMENT_TROPHY_DESC|100
EM_BACK_CH_389=CHALLENGE_EQUIPMENT_HACK_DESC|300
EM_BACK_CH_394=CHALLENGE_PERK_FLAK_DESC|100
EM_BACK_CH_399=CHALLENGE_PERK_GHOST_DESC|100
EM_BACK_CH_404=CHALLENGE_PERK_BLIND_EYE_DESC|200
EM_BACK_CH_409=CHALLENGE_PERK_HARDLINE_DESC|200
EM_BACK_CH_414=CHALLENGE_PERK_LIGHTWEIGHT_DESC|500
EM_BACK_CH_419=CHALLENGE_PERK_COLD_BLOODED_DESC|500
EM_BACK_CH_424=CHALLENGE_PERK_HARD_WIRED_DESC|100
EM_BACK_CH_429=CHALLENGE_PERK_SCAVENGER_DESC|250
EM_BACK_CH_434=CHALLENGE_PERK_FAST_HANDS_DESC|100
EM_BACK_CH_439=CHALLENGE_PERK_TOUGHNESS_DESC|100
EM_BACK_CH_444=CHALLENGE_PERK_ENGINEER_DESC|250
EM_BACK_CH_449=CHALLENGE_PERK_DEAD_SILENCE_DESC|500
EM_BACK_CH_454=CHALLENGE_PERK_EXTREME_CONDITIONING_DESC|200
EM_BACK_CH_459=CHALLENGE_PERK_TACTICAL_MASK_DESC|100
EM_BACK_CH_464=CHALLENGE_PERK_DEXTERITY_DESC|100
EM_BACK_CH_469=CHALLENGE_PERK_AWARENESS_DESC|500
EM_BACK_CH_474_BONUSCARD_PRIMARY_GUNFIGHTER=CHALLENGE_WILDCARDS_PRIMARY_GUNFIGHTER_DESC|500
EM_BACK_CH_479_BONUSCARD_SECONDARY_GUNFIGHTER=CHALLENGE_WILDCARDS_SECONDARY_GUNFIGHTER_DESC|500
EM_BACK_CH_484_BONUSCARD_OVERKILL=CHALLENGE_WILDCARDS_OVERKILL_DESC|500
EM_BACK_CH_489_BONUSCARD_DANGER_CLOSE=CHALLENGE_WILDCARDS_DANGER_CLOSE_DESC|100
EM_BACK_CH_494_BONUSCARD_TWO_TACTICALS=CHALLENGE_WILDCARDS_TACTICIAN_DESC|500
EM_BACK_CH_499_BONUSCARD_PERK_1_GREED=CHALLENGE_WILDCARDS_PERK_1_DESC|500
EM_BACK_CH_504_BONUSCARD_PERK_2_GREED=CHALLENGE_WILDCARDS_PERK_2_DESC|500
EM_BACK_CH_509_BONUSCARD_PERK_3_GREED=CHALLENGE_WILDCARDS_PERK_3_DESC|500
EM_BACK_CH_514=CHALLENGE_X_RAY_VISION_DESC|50
EM_BACK_CH_517=CHALLENGE_SPOTTER_DESC|50
EM_BACK_CH_520=CHALLENGE_LAID_TO_REST_DESC|50
EM_BACK_CH_523=CHALLENGE_STALKING_PREY_DESC|50
EM_BACK_CH_535=CHALLENGE_BOOT_CAMP_GRADUATE_DESC|23
EM_BACK_CH_538=CHALLENGE_BLOODTHIRSTY_KILLER_DESC|30
EM_BACK_CH_541=CHALLENGE_MERCILESS_KILLER_DESC|15
EM_BACK_CH_544=CHALLENGE_RUTHLESS_KILLER_DESC|5
EM_BACK_CH_547=CHALLENGE_RELENTLESS_KILLER_DESC|3
EM_BACK_CH_549=CHALLENGE_NUCLEAR_KILLER_DESC|1
EM_BACK_CH_552=CHALLENGE_DOUBLE_KILLER_DESC|20
EM_BACK_CH_555=CHALLENGE_TRIPLE_KILLER_DESC|20
EM_BACK_CH_559=CHALLENGE_MEGA_KILLER_DESC|1
EM_BACK_CH_560=CHALLENGE_ULTRA_KILLER_DESC|1
EM_BACK_CH_561=CHALLENGE_CHAIN_KILLER_DESC|1
EM_BACK_CH_564=CHALLENGE_FOUR_PIECE_DINNER_DESC|10
EM_BACK_CH_565=CHALLENGE_MASTER_KILLER_DESC|29
EM_BACK_CH_568=CHALLENGE_BACKFIRE_DESC|25
EM_BACK_CH_571=CHALLENGE_HEARTBREAKER_DESC|25
EM_BACK_CH_574=CHALLENGE_FROM_THE_GRAVE_DESC|25
EM_BACK_CH_577=CHALLENGE_SNEAK_ATTACK_DESC|25
EM_BACK_CH_580=CHALLENGE_UNFORGIVING_DESC|25
EM_BACK_CH_583=CHALLENGE_STICKY_BOMBER_DESC|25
EM_BACK_CH_592=CHALLENGE_MASTER_OF_HUMILIATION_DESC|26
EM_BACK_CH_595=CHALLENGE_MASTER_CHEF_DESC|50
EM_BACK_CH_608=CHALLENGE_RETURN_TO_SENDER_DESC|25
EM_BACK_CH_611=CHALLENGE_MOVIE_STAR_DESC|25
EM_BACK_CH_615=CHALLENGE_SITUATIONAL_AWARENESS_DESC|25
EM_BACK_CH_627=CHALLENGE_PRECISION_MASTER_DESC|21
EM_BACK_CH_632=CHALLENGE_LIFETIME_SCORE_DESC|1500000
EM_BACK_CH_637=CHALLENGE_LIFETIME_WINS_DESC|500
EM_BACK_CH_642=CHALLENGE_LIFETIME_TOP3_DESC|250
EM_BACK_CH_647=CHALLENGE_LIFETIME_HC_SCORE_DESC|100000
EM_BACK_CH_653=CHALLENGE_LIFETIME_HC_WINS_DESC|250
EM_BACK_CH_657=CHALLENGE_LIFETIME_HC_TOP3_DESC|250
EM_BACK_CH_662=CHALLENGE_LIFETIME_MT_SCORE_DESC|100000
EM_BACK_CH_667=CHALLENGE_LIFETIME_MT_WINS_DESC|250
EM_BACK_CH_672=CHALLENGE_LIFETIME_MT_TOP3_DESC|250
EM_BACK_CH_673=CHALLENGE_COMPLETE_ALL_CAREER_OPS_DESC|45
EM_BACK_CH_678=CHALLENGE_LIFETIME_KILLS_DESC|10000
EM_BACK_CH_683=CHALLENGE_LIFETIME_HEADSHOTS_DESC|1000
EM_BACK_CH_688_KILLSTREAK=CHALLENGE_LIFETIME_CATEGORY_WEAPON_KILLS_DESC|1000
EM_BACK_CH_688_WEAPON_ASSAULT=CHALLENGE_LIFETIME_CATEGORY_WEAPON_KILLS_DESC|1000
EM_BACK_CH_688_WEAPON_CQB=CHALLENGE_LIFETIME_CATEGORY_WEAPON_KILLS_DESC|1000
EM_BACK_CH_688_WEAPON_LMG=CHALLENGE_LIFETIME_CATEGORY_WEAPON_KILLS_DESC|1000
EM_BACK_CH_688_WEAPON_PISTOL=CHALLENGE_LIFETIME_CATEGORY_WEAPON_KILLS_DESC|1000
EM_BACK_CH_688_WEAPON_SMG=CHALLENGE_LIFETIME_CATEGORY_WEAPON_KILLS_DESC|1000
EM_BACK_CH_688_WEAPON_SNIPER=CHALLENGE_LIFETIME_CATEGORY_WEAPON_KILLS_DESC|1000
EM_BACK_CH_693=CHALLENGE_LIFETIME_KILLSTREAK_ASSIST_SCORE_DESC|10000
EM_BACK_CH_700=CHALLENGE_COMBAT_EFFICIENCY_STACKFIRE_KILLS_DESC|500
EM_BACK_CH_770_CONF=CHALLENGE_SCORE_DESC|50000
EM_BACK_CH_770_CTF=CHALLENGE_SCORE_DESC|50000
EM_BACK_CH_770_DEM=CHALLENGE_SCORE_DESC|50000
EM_BACK_CH_770_DM=CHALLENGE_SCORE_DESC|50000
EM_BACK_CH_770_DOM=CHALLENGE_SCORE_DESC|50000
EM_BACK_CH_770_HQ=CHALLENGE_SCORE_DESC|50000
EM_BACK_CH_770_SD=CHALLENGE_SCORE_DESC|50000
EM_BACK_CH_770_TDM=CHALLENGE_SCORE_DESC|50000
EM_BACK_CH_773_CONF=CHALLENGE_TOP3_DESC|50
EM_BACK_CH_773_CTF=CHALLENGE_TOP3_DESC|50
EM_BACK_CH_773_DEM=CHALLENGE_TOP3_DESC|50
EM_BACK_CH_773_DM=CHALLENGE_TOP3_DESC|50
EM_BACK_CH_773_DOM=CHALLENGE_TOP3_DESC|50
EM_BACK_CH_773_GUN=CHALLENGE_TOP3_DESC|50
EM_BACK_CH_773_HQ=CHALLENGE_TOP3_DESC|50
EM_BACK_CH_773_KOTH=CHALLENGE_TOP3_DESC|50
EM_BACK_CH_773_OIC=CHALLENGE_TOP3_DESC|50
EM_BACK_CH_773_SAS=CHALLENGE_TOP3_DESC|50
EM_BACK_CH_773_SD=CHALLENGE_TOP3_DESC|50
EM_BACK_CH_773_SHRP=CHALLENGE_TOP3_DESC|50
EM_BACK_CH_773_TDM=CHALLENGE_TOP3_DESC|50
EM_BACK_CH_776_DM=CHALLENGE_TOPPLAYER_DESC|50
EM_BACK_CH_779_CONF=CHALLENGE_WINS_DESC|50
EM_BACK_CH_779_CTF=CHALLENGE_WINS_DESC|50
EM_BACK_CH_779_DEM=CHALLENGE_WINS_DESC|50
EM_BACK_CH_779_DM=CHALLENGE_WINS_DESC|50
EM_BACK_CH_779_DOM=CHALLENGE_WINS_DESC|50
EM_BACK_CH_779_GUN=CHALLENGE_WINS_DESC|50
EM_BACK_CH_779_HQ=CHALLENGE_WINS_DESC|50
EM_BACK_CH_779_KOTH=CHALLENGE_WINS_DESC|50
EM_BACK_CH_779_OIC=CHALLENGE_WINS_DESC|50
EM_BACK_CH_779_SAS=CHALLENGE_WINS_DESC|50
EM_BACK_CH_779_SD=CHALLENGE_WINS_DESC|50
EM_BACK_CH_779_SHRP=CHALLENGE_WINS_DESC|50
EM_BACK_CH_779_TDM=CHALLENGE_WINS_DESC|50
EM_BACK_CH_782_DEM=CHALLENGE_DESTRUCTIONS_DESC|50
EM_BACK_CH_782_SD=CHALLENGE_DESTRUCTIONS_DESC|50
EM_BACK_CH_785_CTF=CHALLENGE_CAPTURES_DESC|100
EM_BACK_CH_785_DOM=CHALLENGE_CAPTURES_DESC|100
EM_BACK_CH_785_HQ=CHALLENGE_CAPTURES_DESC|100
EM_BACK_CH_788_CTF=CHALLENGE_RETURNS_DESC|100
EM_BACK_CH_791_CTF=CHALLENGE_OFFENDS_DESC|200
EM_BACK_CH_791_DEM=CHALLENGE_OFFENDS_DESC|200
EM_BACK_CH_791_DOM=CHALLENGE_OFFENDS_DESC|200
EM_BACK_CH_791_HQ=CHALLENGE_OFFENDS_DESC|200
EM_BACK_CH_794_CTF=CHALLENGE_DEFENDS_DESC|200
EM_BACK_CH_794_DEM=CHALLENGE_DEFENDS_DESC|200
EM_BACK_CH_794_DOM=CHALLENGE_DEFENDS_DESC|200
EM_BACK_CH_794_HQ=CHALLENGE_DEFENDS_DESC|200
EM_BACK_CH_797_DEM=CHALLENGE_DEFUSES_DESC|50
EM_BACK_CH_797_SD=CHALLENGE_DEFUSES_DESC|50
EM_BACK_CH_803=CHALLENGE_ACTIONABLE_INTEL_DESC|100
EM_BACK_CH_806=CHALLENGE_BAKED_TO_PERFECTION_DESC|100
EM_BACK_CH_809=CHALLENGE_COUNTER_INTELLIGENCE_DESC|100
EM_BACK_CH_812=CHALLENGE_EYES_IN_THE_SKY_DESC|100
EM_BACK_CH_815=CHALLENGE_DOWN_AND_OUT_DESC|100
EM_BACK_CH_819=CHALLENGE_UAV_SUPPORT_DESC|5000
EM_BACK_CH_823=CHALLENGE_HPM_SUPPORT_DESC|500
EM_BACK_CH_827=CHALLENGE_COUNTER_UAV_SUPPORT_DESC|5000
EM_BACK_CH_831=CHALLENGE_EMP_SUPPORT_DESC|2500
EM_BACK_CH_835=CHALLENGE_VSAT_SUPPORT_DESC|2500
EM_BACK_CH_859_DM=CHALLENGE_GM_NUKED_OUT_DESC|1
EM_BACK_CH_868_CTF=CHALLENGE_GM_ASSASINATION_DESC|50
EM_BACK_CH_871_CTF=CHALLENGE_GM_ESCORT_DESC|50
EM_BACK_CH_880_DOM=CHALLENGE_GM_TRIP_CAP_DESC|1
EM_BACK_CH_904=CHALLENGE_JUNKYARD_DESC|50
EM_BACK_CH_908=CHALLENGE_ANTI_AIR_SPECIALIST_DESC|75
EM_BACK_CH_940_TDM=CHALLENGE_MASTERY_GAMEMODE_DESC|11
EM_BACK_CH_941_DM=CHALLENGE_MASTERY_GAMEMODE_DESC|8
EM_BACK_CH_942_DOM=CHALLENGE_MASTERY_GAMEMODE_DESC|13
EM_BACK_CH_943_SD=CHALLENGE_MASTERY_GAMEMODE_DESC|12
EM_BACK_CH_944_DEM=CHALLENGE_MASTERY_GAMEMODE_DESC|11
EM_BACK_CH_945_CTF=CHALLENGE_MASTERY_GAMEMODE_DESC|10
EM_BACK_CH_946_HQ=CHALLENGE_MASTERY_GAMEMODE_DESC|7
EM_BACK_CH_947_KOTH=CHALLENGE_MASTERY_GAMEMODE_DESC|6
EM_BACK_CH_948_CONF=CHALLENGE_MASTERY_GAMEMODE_DESC|3
EM_BACK_CH_949_SHRP=CHALLENGE_MASTERY_GAMEMODE_DESC|2
EM_BACK_CH_950_SAS=CHALLENGE_MASTERY_GAMEMODE_DESC|2
EM_BACK_CH_951_OIC=CHALLENGE_MASTERY_GAMEMODE_DESC|2
EM_BACK_CH_952_GUN=CHALLENGE_MASTERY_GAMEMODE_DESC|2
EM_BACK_DRAGONFIRE=MENU_DIGITAL_UNLOCK_DRAGONFIRE_DESC|0
EM_BACK_ELITE_FOUNDER=MENU_DIGITAL_UNLOCK_ELITE_FOUNDER_EM_DESC|0
EM_BACK_ELITE_MEMBER=MENU_DIGITAL_UNLOCK_ELITE_MEMBER_EM_DESC|0
EM_BACK_EXPERT_870MCS=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_AN94=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_AS50=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_BALLISTA=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_BERETTA93R=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_CROSSBOW=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_DSR50=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_EVOSKORPION=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_FHJ18=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_FIVESEVEN=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_FNP45=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_HAMR=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_HK416=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_INSAS=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_JUDGE=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_KARD=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_KNIFE_BALLISTIC=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_KSG=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_LSAT=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_MK48=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_MP7=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_PDW57=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_PEACEKEEPER=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_QBB95=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_QCW05=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_RIOTSHIELD=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_SA58=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_SAIGA12=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_SARITCH=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_SCAR=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_SIG556=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_SMAW=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_SRM1216=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_SVU=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_TAR21=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_TYPE95=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_USRPG=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_VECTOR=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_EXPERT_XM8=CHALLENGE_MASTERY_EXPERT_DESC|14
EM_BACK_FRESH_START=CHALLENGE_FRESH_START_DESC|1
EM_BACK_GHOST=MPUI_DIGITAL_UNLOCK_IW_GHOST_DESC|0
EM_BACK_MASTERY_870MCS=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_AN94=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_AS50=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_BALLISTA=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_BERETTA93R=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_CROSSBOW=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_DSR50=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_EVOSKORPION=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_FHJ18=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_FIVESEVEN=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_FNP45=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_HAMR=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_HK416=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_INSAS=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_JUDGE=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_KARD=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_KNIFE_BALLISTIC=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_KSG=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_LSAT=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_MK48=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_MP7=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_PDW57=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_PEACEKEEPER=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_QBB95=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_QCW05=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_RIOTSHIELD=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_SA58=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_SAIGA12=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_SARITCH=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_SCAR=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_SIG556=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_SMAW=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_SRM1216=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_SVU=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_TAR21=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_TYPE95=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_USRPG=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_VECTOR=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MASTERY_XM8=CHALLENGE_MASTERY_WEAPON_MASTERY_DESC|15
EM_BACK_MAXLEVEL_870MCS=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_AN94=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_AS50=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_BALLISTA=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_BERETTA93R=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_CROSSBOW=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_DSR50=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_EVOSKORPION=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_FHJ18=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_FIVESEVEN=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_FNP45=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_HAMR=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_HK416=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_INSAS=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_JUDGE=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_KARD=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_KNIFE_BALLISTIC=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_KSG=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_LSAT=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_MK48=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_MP7=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_PDW57=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_PEACEKEEPER=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_QBB95=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_QCW05=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_RIOTSHIELD=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_SA58=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_SAIGA12=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_SARITCH=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_SCAR=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_SIG556=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_SMAW=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_SRM1216=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_SVU=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_TAR21=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_TYPE95=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_USRPG=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_VECTOR=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_MAXLEVEL_XM8=CHALLENGE_MASTERY_MARKSMAN_DESC|1
EM_BACK_NUKETOWN_2025=MENU_DIGITAL_UNLOCK_NT_2025_DESC|0
EM_BACK_NUKETOWN_Z=MENU_DIGITAL_UNLOCK_NT_Z_DESC|0
EM_BACK_ROXANN=MPUI_ROXANN_DESC|0
EM_BACK_SEASONPASS=MENU_DIGITAL_UNLOCK_SEASONPASS_DESC|0
]==]

-- NOT RETAIL (2026-12-14): a chave do catalogo chega em caixa mista, mas o nome TEM de sair da
-- tabela em qualquer caixa: com o teste exato, uma chave que o engine devolve em CAIXA ALTA
-- ("EM_BACK_MAXLEVEL_KARD") nao achava a linha e a tela mostrava a chave crua -- a maioria dos
-- cartoes de desafio. A tabela guarda as duas formas.
local emblemNameTable
local function emblemCardName(key)
	if key == nil then return nil end
	if emblemNameTable == nil then
		emblemNameTable = {}
		for line in string.gmatch(EMBLEM_CARD_NAMES, "[^\r\n]+") do
			local k, v = string.match(line, "^([^=]+)=(.*)$")
			if k ~= nil then
				emblemNameTable[k] = v
				emblemNameTable[string.upper(k)] = v
			end
		end
	end
	return emblemNameTable[key] or emblemNameTable[string.upper(tostring(key))]
end

-- A rectangle in the cell's own coordinates: (x0, y0) and (x1, y1) measured from its top-left corner.
-- With both anchors on a side LUI takes the far value as an inset from that edge, so x1 / y1 have to be
-- given as -(size - coordinate); a plain coordinate there stretched the strip over the whole cell.
local function emblemQuad(cell, r, g, b, width, height, x0, y0, x1, y1)
	local quad = LUI.UIImage.new()
	quad:setLeftRight(true, true, x0, -(width - x1))
	quad:setTopBottom(true, true, y0, -(height - y1))
	quad:setRGB(r, g, b)
	cell:addElement(quad)
	return quad
end

local function emblemBackgroundCell(parent, controller, id, index, selectedIndex, left, right, top, bottom)
	local cell = LUI.UIElement.new()
	cell:setLeftRight(true, false, left, right)
	cell:setTopBottom(true, false, top, bottom)
	local width = right - left
	local height = bottom - top
	local cardLeft = EMBLEM_CARD_INSET_X
	local cardTop = EMBLEM_CARD_INSET_Y
	local cardRight = width - EMBLEM_CARD_INSET_X
	local cardBottom = height - EMBLEM_CARD_INSET_Y
	local function box(r, g, b, x0, y0, x1, y1)
		return emblemQuad(cell, r, g, b, width, height, x0, y0, x1, y1)
	end
	-- The well: retail's card is a dark plate, and the art sits inside it instead of filling the slot.
	box(0.12, 0.12, 0.13, cardLeft, cardTop, cardRight, cardBottom)
	local spec = CoD.EmblemBackgroundSelector
	local aspect = (spec ~= nil and spec.EmblemBackgroundAspectRatio) or 4
	local artLeft = cardLeft + EMBLEM_ART_INSET
	local artRight = cardRight - EMBLEM_ART_INSET
	local artHeight = (artRight - artLeft) / aspect
	local artTop = cardTop + ((cardBottom - cardTop) - artHeight) / 2
	-- NOT RETAIL (2026-12-14): o cartao bloqueado e' o do retail: a placa fica escura e o cadeado
	-- aparece no centro, sem a arte. A captura do usuario mostrava a arte de todo cartao (pareciam
	-- todos abertos), porque a grade nunca perguntava se o cartao estava liberado.
	local unlocked = true
	if IX.emblemCardUnlocked ~= nil then unlocked = IX.emblemCardUnlocked(controller, id) end
	local image = LUI.UIImage.new()
	image:setLeftRight(true, true, artLeft, -(width - artRight))
	image:setTopBottom(true, true, artTop, -(height - (artTop + artHeight)))
	local material = UIExpression.EmblemBackgroundMaterial(controller, id)
	local registered = nil
	if material ~= nil and material ~= "" then registered = RegisterMaterial(material) end
	-- Uma UIImage sem material desenha branco: sem arte o cartao fica so' com a placa.
	if registered ~= nil and registered ~= 0 and unlocked then
		image:setImage(registered)
	else
		image:hide()
	end
	cell:addElement(image)
	if not unlocked then
		local lock = LUI.UIImage.new()
		local lockSize = 30
		lock:setLeftRight(false, false, -lockSize / 2, lockSize / 2)
		lock:setTopBottom(false, false, -lockSize / 2, lockSize / 2)
		-- O material do cadeado do lobby/CAC; os nomes menores ficam como reserva.
		local lockMaterial = RegisterMaterial("menu_mp_lobby_locked_big")
		if lockMaterial == nil or lockMaterial == 0 then lockMaterial = RegisterMaterial("menu_mp_lobby_locked") end
		if lockMaterial == nil or lockMaterial == 0 then lockMaterial = RegisterMaterial("lock") end
		if lockMaterial ~= nil and lockMaterial ~= 0 then
			lock:setImage(lockMaterial)
			lock:setRGB(0.78, 0.78, 0.78)
			lock:setAlpha(0.95)
			cell:addElement(lock)
		end
	end
	-- The card's edge: retail outlines the card under the pointer in orange and leaves the others with
	-- the grey-blue line. Both edges are built once and only one set is shown, so the hover can move the
	-- outline without rebuilding the page (the stock screen draws it only at its selected index, which is
	-- why the pointer used to sit on one card while the outline stayed on another).
	local orange, grey = {}, {}
	local function outline(list, r, g, b, thickness)
		list[#list + 1] = box(r, g, b, cardLeft, cardTop, cardRight, cardTop + thickness)
		list[#list + 1] = box(r, g, b, cardLeft, cardBottom - thickness, cardRight, cardBottom)
		list[#list + 1] = box(r, g, b, cardLeft, cardTop, cardLeft + thickness, cardBottom)
		list[#list + 1] = box(r, g, b, cardRight - thickness, cardTop, cardRight, cardBottom)
	end
	outline(orange, 0.89, 0.43, 0.12, 2)
	outline(grey, 0.21, 0.21, 0.21, 1)
	cell.uncEmblemIndex = index
	cell.uncEmblemSetSelected = function(self, selected)
		for i = 1, #orange do
			if selected then
				orange[i]:show()
				grey[i]:hide()
			else
				orange[i]:hide()
				grey[i]:show()
			end
		end
	end
	cell:uncEmblemSetSelected(index == selectedIndex)
	parent:addElement(cell)
	return cell
end

-- The pointer's cell: the grid's own geometry, measured from the tab element's rect (the same
-- element:getRect the retail mouse code uses, EmblemEditorColorsRGB.lua Bar_MouseUpdate). x / y come
-- from the C mouse events' designX / designY (LUI_CoD_SetDesignCursor, lui_cod_events.cpp), which are
-- already in that rect's space.
local function emblemGridIndexAt(tab, grid, x, y)
	if x == nil or y == nil then return nil end
	-- NOT RETAIL (2026-12-14): antes o teste era so' a geometria do tab (py / cellH), mas o tab tem
	-- cabecalho e margens: o ponteiro sobre um cartao acendia o contorno do cartao de baixo (a
	-- captura do usuario). Agora cada celula e' testada pelo retangulo dela mesma, que e' o que a
	-- tela desenha.
	if grid.cells ~= nil then
		for index, cell in pairs(grid.cells) do
			local ok, left, top, right, bottom = pcall(function() return cell:getRect() end)
			if ok and left ~= nil and top ~= nil and right ~= nil and bottom ~= nil then
				if x >= left and x <= right and y >= top and y <= bottom then return index end
			end
		end
	end
	-- Sem os retangulos (a montagem roda antes do layout do menu): a geometria do tab.
	local left, top, right, bottom = tab:getRect()
	if left == nil or top == nil or right == nil or bottom == nil then return nil end
	local px = x - left
	local py = y - top
	if px < 0 or py < 0 or px >= (right - left) or py >= (bottom - top) then return nil end
	local col = math.floor(px / grid.cellW)
	local row = math.floor(py / grid.cellH) + grid.firstRow
	if col < 0 or col >= grid.cols or row < 0 then return nil end
	local index = row * grid.cols + col
	if index < 0 or index >= grid.count then return nil end
	return index
end

-- The menu, from the tab: it is the element that carries challengeName (createMenu adds the grid and the
-- pane to the menu, and the tab lives inside the grid). Four levels is more than enough.
local function emblemPreviewMenu(tab)
	local node = tab
	for _ = 1, 4 do
		if node == nil then return nil end
		if node.challengeName ~= nil then return node end
		if node.getParent == nil then return nil end
		node = node:getParent()
	end
	return nil
end

-- The selected card in the left pane, in the menu's own space: challengeName is added to the menu at
-- left 0 / top BackgroundTitleY (EmblemBackgroundSelector.lua:62-65), so the card goes at the same left
-- edge, EMBLEM_PREVIEW_GAP above the name. It is placed from the screen's constants, not from live rects:
-- the first call happens while the tab is being built, before the menu has been laid out.
IX.emblemPreviewUpdate = function(menu, controller, id)
	if menu == nil or menu.addElement == nil then return end
	local preview = menu.uncEmblemPreview
	if preview == nil then
		preview = LUI.UIImage.new()
		menu:addElement(preview)
		menu.uncEmblemPreview = preview
	end
	local spec = CoD.EmblemBackgroundSelector
	local width = 240
	local height = 60
	local titleY = 180
	if spec ~= nil then
		width = spec.EmblemBackgroundPreviewWidth or width
		height = spec.EmblemBackgroundPreviewHeight or height
		titleY = spec.BackgroundTitleY or titleY
	end
	local top = titleY - height - EMBLEM_PREVIEW_GAP
	preview:setLeftRight(true, false, 0, width)
	preview:setTopBottom(true, false, top, top + height)
	local registered = nil
	if id ~= nil and id >= 0 then
		local material = UIExpression.EmblemBackgroundMaterial(controller, id)
		if material ~= nil and material ~= "" then registered = RegisterMaterial(material) end
	end
	if registered ~= nil and registered ~= 0 then
		preview:setImage(registered)
		preview:show()
	else
		-- A UIImage without a material draws white; hide instead of showing an empty white card.
		preview:hide()
	end
end

IX.setupEmblemBackgrounds = function(tab, controller, selectedIndex, filterId, startRow, endRow)
	-- Only the cells this builder added go: the tab also carries the gamepad repeaters.
	IX.installEmblemInfo()
	-- Diagnostico dos challenges: uma vez por sessao, lista as estatisticas do perfil.
	pcall(IX.emblemLogProfileStats, controller)
	local cells = tab.uncEmblemCells
	if cells ~= nil then
		for i = 1, #cells do tab:removeElement(cells[i]) end
	end
	cells = {}
	tab.uncEmblemCells = cells
	tab.uncEmblemSelectedIndex = selectedIndex
	tab.uncEmblemGrid = nil
	local count = tab.actualTotalBackgrounds or 0
	local spec = CoD.EmblemBackgroundSelector
	if count <= 0 or spec == nil then return end
	local rows = spec.BackgroundRowsPerPage
	local cols = spec.BackgroundColumnsPerPage
	local cellW = spec.GridWidth / cols
	local cellH = (spec.GridHeight - (CoD.textSize.Default + 10)) / rows
	-- The stock screen hands absolute rows (StartingRowNumber / EndingRowNumber) and pages them itself, so
	-- they can land past the tab's last card. Clamping them to the tab's own pages is what keeps a scroll
	-- from drawing anything the tab does not hold.
	local lastPageRow = math.max(math.ceil(count / cols) - rows, 0)
	local firstRow = math.min(math.max(startRow or 0, 0), lastPageRow)
	local lastRow = math.min(endRow or (firstRow + rows), firstRow + rows)
	local byIndex = {}
	for row = firstRow, lastRow - 1 do
		for col = 0, cols - 1 do
			local index = row * cols + col
			if index < count then
				local id = Engine.GetEmblemFilterBGId(controller, filterId, index)
				if id ~= nil and id >= 0 then
					-- Confere o catalogo sem passar o ponteiro: uma linha por id, com a chave e a familia.
					IX.emblemCardLog = IX.emblemCardLog or {}
					if not IX.emblemCardLog[id] then
						IX.emblemCardLog[id] = true
						log("EMBLEM: aba id " .. tostring(id) .. " chave " ..
							tostring(IX.emblemCardKey(controller, id)) .. " familia " ..
							tostring(IX.emblemCardCategory(controller, id)))
					end

					local top = (row - firstRow) * cellH
					local cell = emblemBackgroundCell(tab, controller, id, index, selectedIndex,
						col * cellW, (col + 1) * cellW, top, top + cellH)
					cells[#cells + 1] = cell
					byIndex[index] = cell
				end
			end
		end
	end

	-- The tab handles the pointer itself: a cell only gets the mouse over its own art, and the hover has to
	-- keep working across the frame and the gaps. "mousemove"/"mouseup" are the two names the client's C
	-- sends to the root (lui_cod_events.cpp).
	if not tab.uncEmblemMouse then
		tab.uncEmblemMouse = true
		if tab.setHandleMouse ~= nil then tab:setHandleMouse(true) end
		-- The same design point: mousemove / mouseup carry designX / designY, leftmouseup carries x / y.
		local function emblemEventPoint(event)
			local x = event.designX
			local y = event.designY
			if x == nil then x = event.x end
			if y == nil then y = event.y end
			return x, y
		end
		tab:registerEventHandler("mousemove", function(element, event)
			local grid = element.uncEmblemGrid
			if grid == nil or event == nil then return end
			local index = emblemGridIndexAt(element, grid, emblemEventPoint(event))
			if index == nil or index == element.uncEmblemSelectedIndex then return end
			local previous = element.uncEmblemSelectedIndex
			element.uncEmblemSelectedIndex = index
			-- O stock le' o selecionado do proprio tab: manter o campo igual evita que um redesenho
			-- dele (ou o clique) volte o contorno para o cartao antigo.
			element.selectedBackgroundIndex = index
			-- O contorno laranja segue o ponteiro, como no stock: os cartoes que nao estao sob o mouse
			-- voltam para a linha cinza.
			if grid.cells ~= nil then
				local old = grid.cells[previous]
				if old ~= nil and old.uncEmblemSetSelected ~= nil then old:uncEmblemSetSelected(false) end
				local newCell = grid.cells[index]
				if newCell ~= nil and newCell.uncEmblemSetSelected ~= nil then newCell:uncEmblemSetSelected(true) end
			end
			-- O painel da esquerda (arte e nome) tambem acompanha o ponteiro.
			local id = Engine.GetEmblemFilterBGId(grid.controller, grid.filterId, index)
			if grid.previewMenu ~= nil and id ~= nil and id >= 0 and IX.emblemInfoUpdate ~= nil then
				pcall(IX.emblemInfoUpdate, grid.previewMenu, grid.controller, id)
			end
			grid.hoverLogs = (grid.hoverLogs or 0) + 1
			if grid.hoverLogs <= 12 then
				log("[emblem] hover card=" .. tostring(index) .. " id=" .. tostring(id))
			end
			element:processEvent({name = "selection_changed", controller = grid.controller, iconIndex = index})
		end)
		local function emblemTabClicked(element, event)
			if event == nil then return end
			if event.button ~= nil and event.button ~= "left" then return end
			local grid = element.uncEmblemGrid
			if grid == nil then return end
			local index = emblemGridIndexAt(element, grid, emblemEventPoint(event))
			if index == nil then return end
			-- Retail re-selects on every click: no "already clicked this cell" guard, so a click always
			-- reaches the screen's selection_clicked -> select_button_pressed.
			element:processEvent({name = "selection_clicked", controller = grid.controller, iconIndex = index})
		end
		tab:registerEventHandler("mouseup", emblemTabClicked)
		tab:registerEventHandler("leftmouseup", emblemTabClicked)
	end
	local previewMenu = emblemPreviewMenu(tab)
	if previewMenu ~= nil then
		-- O menu registrou o handler do painel na criacao e o `registerEventHandler` guarda a funcao
		-- daquele momento: trocar o campo da tabela depois nao muda a copia dele. Por isso o handler
		-- do painel e' registrado de novo aqui, para o nome/descricao do cartao virem de
		-- IX.emblemInfoUpdate e nao da chave crua que o stock desenhava (a captura com
		-- "EM_BACK_CH_474_bonuscard_primary_gunfighter").
		previewMenu.uncEmblemTab = tab
		if type(previewMenu.registerEventHandler) == "function" and not previewMenu.uncEmblemPaneHooked then
			previewMenu.uncEmblemPaneHooked = true
			previewMenu:registerEventHandler("set_default_background_information", function(menu, event)
				local owner = menu and menu.uncEmblemTab
				if owner == nil or owner.uncEmblemGrid == nil then return false end
				local grid = owner.uncEmblemGrid
				local id = Engine.GetEmblemFilterBGId(grid.controller, grid.filterId,
					owner.selectedBackgroundIndex or 0)
				IX.emblemInfoUpdate(menu, grid.controller, id)
				return true
			end)
		end
	end
	tab.uncEmblemGrid = {controller = controller, filterId = filterId, firstRow = firstRow, cellW = cellW,
		cellH = cellH, cols = cols, count = count, cells = byIndex, previewMenu = previewMenu}
	if previewMenu ~= nil then
		-- The pane is updated here, not left to the screen's set_default_background_information: the menu
		-- registers that handler at creation and registerEventHandler keeps the function value it saw then,
		-- so the pane's own copy is the stock one. This calls the same update the stock handler lands in,
		-- with the card this page just drew as the selected one.
		local selectedId = Engine.GetEmblemFilterBGId(controller, filterId, selectedIndex)
		if IX.emblemInfoUpdate ~= nil then
			IX.emblemInfoUpdate(previewMenu, controller, selectedId)
		else
			IX.emblemPreviewUpdate(previewMenu, controller, selectedId)
		end
	end
end

CoD.uncSetupEmblemBackgrounds = IX.setupEmblemBackgrounds

-- NOT RETAIL (2026-12-08): UIElement:setupDrawBackgroundById (t6mp 006ace60) e' um dos metodos que este
-- cliente ainda deixa no SOFTTRAP, entao o 4:1 do SHOWCASE do Career nunca desenhava: o slot recebia o
-- id certo do Engine.GetCombatRecordBackgroundId mas a imagem ficava preta. O corpo stock so' poe no
-- elemento o material do calling card daquele id; a arte vem de UIExpression.EmblemBackgroundMaterial,
-- a mesma expressao que a grade dos CALLING CARDS usa. O controlador fica em 0 porque o metodo stock
-- recebe so' (element, id) e o CRCareer e' sempre do perfil local.
CoD.uncSetupDrawBackgroundById = function(element, id)
	if element == nil or type(element.setImage) ~= "function" then
		log("IDENTITY: calling card sem elemento ou setImage")
		return
	end
	id = tonumber(id)
	if id == nil or id <= 0 then
		log("IDENTITY: calling card sem id (" .. tostring(id) .. ")")
		return
	end
	if type(UIExpression.EmblemBackgroundMaterial) ~= "function" then
		log("IDENTITY: calling card sem UIExpression.EmblemBackgroundMaterial")
		return
	end
	local ok, name = pcall(UIExpression.EmblemBackgroundMaterial, 0, id)
	if not ok or type(name) ~= "string" or name == "" then
		log("IDENTITY: calling card id=" .. tostring(id) .. " sem material (" .. tostring(name) .. ")")
		return
	end
	local material = RegisterMaterial(name)
	if material == nil or material == 0 then
		log("IDENTITY: calling card id=" .. tostring(id) .. " material " .. name .. " nao registrou")
		return
	end
	log("IDENTITY: calling card id=" .. tostring(id) .. " material=" .. name)
	element:setImage(material)
	if type(element.show) == "function" then element:show() end
end

-- NOT RETAIL (2026-12-14): o fundo do cartao de identidade (o CoD.PlayerIdentity do lobby, do AAR e
-- do placar) e' o calling card do perfil local. O metodo stock (setupMiniIdentity, t6mp 0050dab0) era
-- SOFTTRAP, entao o cartao saia sem arte; o corpo C agora encaminha (elemento) para ca', e esta funcao
-- usa o mesmo caminho do SHOWCASE do Career (setupDrawBackgroundById).
CoD.uncSetupMiniIdentity = function(element)
	if element == nil or type(element.setImage) ~= "function" then
		log("IDENTITY: setupMiniIdentity sem elemento ou setImage")
		return
	end
	local id = nil
	if type(Engine.GetEmblemBackgroundId) == "function" then
		local ok, value = pcall(Engine.GetEmblemBackgroundId, 0)
		if ok then id = tonumber(value) end
	end
	log("IDENTITY: setupMiniIdentity id=" .. tostring(id))
	CoD.uncSetupDrawBackgroundById(element, id)
end

-- NOT RETAIL (2026-12-03): the left pane's card name. Retail localises the catalogue's name key
-- (SetDefaultBackgroundInformation, EmblemBackgroundSelector.lua:117). The catalogue's keys are mixed
-- case ("EM_BACK_reticle_11") while the localise files key everything in upper case
-- ("EM_BACK_RETICLE_11", "Jungle Warfare"), so the lookup is retried upper-cased; the 337 backings the
-- English files do not carry at all ("EM_BACK_maxlevel_kard", "EM_BACK_CH_632") come from the generated
-- table above. Building words out of the key stays only as the last resort for a key neither source knows.
-- NOT RETAIL (2026-12-14): o localize deste cliente EMBRULHA a resposta nos marcadores 0x15 (inicio)
-- e 0x14 (fim) -- LUI_CoD_LuaCall_Localize em lui_cod_functions_t0.cpp faz
-- Com_sprintf(out, 0x400, "\x15%s\x14", text) sempre, inclusive quando nao acha o texto e devolve a
-- propria chave. Comparar com a chave sem tirar esses bytes nunca casava
-- ("\x15EM_BACK_DRAGONFIRE\x14" ~= "EM_BACK_DRAGONFIRE"), entao a tabela de nomes era ignorada e a tela
-- desenhava a chave crua (as capturas EM_BACK_DRAGONFIRE / EM_BACK_DRAGONFIRE_DESC). Devolve nil quando
-- o jogo nao traduziu.
IX.emblemLocalizeText = function(key, ...)
	if key == nil or tostring(key) == "" then return nil end
	local ok, text = pcall(Engine.Localize, key, ...)
	if not ok or text == nil then return nil end
	text = tostring(text)
	text = string.gsub(text, "\21", "")
	text = string.gsub(text, "\20", "")
	if text == "" or string.upper(text) == string.upper(tostring(key)) then return nil end
	return text
end

-- NOT RETAIL (2026-12-14): a descricao do cartao de desafio. O stock mostra a do desafio quando o
-- engine responde (GetChallengeInfoByEmblemOrBackingId -> SetBackgroundInformation); aqui essa funcao e'
-- trap e responde nil, entao o painel caia sempre em "Default Calling Card.". A tabela
-- IX.EMBLEM_CARD_CHALLENGES foi gerada FORA do jogo a partir dos arquivos originais: cada chave do
-- catalogo aponta para a linha de mp/statsmilestones1..4.csv que premia aquele cartao (coluna 12 e' o
-- prefixo da chave, a 13 lista os itens), e dela saem a chave da descricao (coluna 5 + "_DESC") e o
-- valor do ultimo tier (coluna 2). O texto vem do localize do jogo com os mesmos argumentos do retail
-- (valor, nome do item, tier). Se o texto nao existir, ficar com placeholders && ou o engine nao
-- traduzir, devolve nil e o cartao usa o texto stock.
-- NOT RETAIL (2026-12-15): o nome do item que entra na descricao. O retail le o tipo do desafio
-- (challengeType) e monta o argumento &&2: nas armas e' o nome da arma, nos gametypes e'
-- `Engine.Localize("MPUI_" .. Engine.GametypeName(itemIndex))` (emblembackgroundselector.lua:439-446).
-- Aqui a chave do cartao ja' traz o gametype no fim ("EM_BACK_CH_770_DOM") e a tabela gerada
-- IX.EMBLEM_GAMETYPE_NAMES da' a chave de localize do nome ("dom=MPUI_DOMINATION"); sem ela, a
-- descricao saia "Earn 5000 Score in ." nos 8 cartoes de SCORE e nos 13 de TOP3 da aba GAME MODES.
IX.emblemGametypeNameMap = function()
	if IX.emblemGametypeNames == nil then
		IX.emblemGametypeNames = {}
		for line in string.gmatch(IX.EMBLEM_GAMETYPE_NAMES or "", "[^\r\n]+") do
			local code, nameKey = string.match(line, "^([^=]+)=(.*)$")
			if code ~= nil and nameKey ~= nil then
				IX.emblemGametypeNames[string.lower(code)] = nameKey
			end
		end
	end
	return IX.emblemGametypeNames
end

IX.emblemCardGametypeName = function(key)
	local code = string.match(tostring(key or ""), "^EM_BACK_CH_%d+_(.+)$")
	if code == nil then return nil end
	code = string.lower(code)
	local names = IX.emblemGametypeNameMap()
	local nameKey = names[code]
	-- A chave do retail ("MPUI_" .. nome) vem primeiro, como no jogo; depois a do gametypestable.
	local attempts = { "MPUI_" .. string.upper(code), nameKey }
	for i = 1, 2 do
		local attempt = attempts[i]
		if attempt ~= nil and attempt ~= "" then
			local text = IX.emblemLocalizeText(attempt)
			if text ~= nil then
				if IX.emblemGametypeSeen == nil then IX.emblemGametypeSeen = {} end
				if not IX.emblemGametypeSeen[code] then
					IX.emblemGametypeSeen[code] = true
					log("EMBLEM: gametype " .. code .. " -> " .. tostring(attempt) .. " = " .. tostring(text))
				end
				return text
			end
		end
	end
	return nil
end

IX.emblemChallengeDescription = function(key, shown, tierGoal)
	if key == nil then return nil end
	if IX.emblemChallengeMap == nil then
		IX.emblemChallengeMap = {}
		for line in string.gmatch(IX.EMBLEM_CARD_CHALLENGES or "", "[^\r\n]+") do
			local k, v = string.match(line, "^([^=]+)=(.*)$")
			if k ~= nil then
				IX.emblemChallengeMap[k] = v
				IX.emblemChallengeMap[string.upper(k)] = v
			end
		end
	end
	local spec = IX.emblemChallengeMap[key] or IX.emblemChallengeMap[string.upper(tostring(key))]
	if spec == nil then return nil end
	local descKey, tableGoal = string.match(spec, "^([^|]+)|(.*)$")
	if descKey == nil then return nil end
	-- NOT RETAIL (2026-12-14): o texto usa a meta do tier atual, como o retail (a linha do tier), e
	-- nao a meta final: o cartao "Top 3 Player" diz "Complete 25 matches...", nao 250.
	local goal = tableGoal
	if tonumber(tierGoal) ~= nil then goal = tostring(tierGoal) end
	-- O retail passa o nome do item no argumento &&2. Nos cartoes de gametype o nome vem do tipo do
	-- desafio (a chave); nos outros o nome que a tela mostra e' item + titulo ("K9 Unit Kills"), entao
	-- o item e' o nome sem a ultima palavra.
	local info = IX.emblemChallengeInfoMap()[key] or IX.emblemChallengeInfoMap()[string.upper(tostring(key))]
	local item = nil
	if info ~= nil and info.group == "gamemode" then item = IX.emblemCardGametypeName(key) end
	if item == nil then
		item = ""
		if shown ~= nil then
			local head = string.match(tostring(shown), "^(.*)%s+%S+$")
			if head ~= nil and head ~= "" then item = head end
		end
	end
	-- NOT RETAIL (2026-12-15): sem o nome do gametype o texto sai quebrado ("Earn 5000 Score in ."),
	-- porque o modo e' o fim da frase. Quando o localize nao devolve o nome, a descricao do desafio e'
	-- descartada e o cartao usa o texto de reserva do painel, em vez de mostrar a frase pela metade.
	if info ~= nil and info.group == "gamemode" and item == "" then
		IX.emblemGametypeMissing = IX.emblemGametypeMissing or {}
		if not IX.emblemGametypeMissing[key] then
			IX.emblemGametypeMissing[key] = true
			log("EMBLEM: sem nome de gametype para " .. tostring(key) .. "; descricao do desafio descartada")
		end
		return nil
	end
	local text = IX.emblemLocalizeText(descKey, goal, item, "")
	if text == nil or string.find(text, "&&", 1, true) ~= nil then return nil end
	return text
end

local function emblemDisplayText(key, fallback)
	if key == nil or key == "" then return fallback end
	local text = IX.emblemLocalizeText(key)
	if text == nil then text = IX.emblemLocalizeText(string.upper(tostring(key))) end
	if text == nil then
		local known = emblemCardName(key)
		if known ~= nil then return known end
		local name = tostring(key)
		name = string.gsub(name, "^EM_BACK_", "")
		name = string.gsub(name, "^EM_BG_", "")
		-- The challenge id says nothing; the challenge after it is the card's name.
		name = string.gsub(name, "^CH_%d+_", "")
		-- "EM_BACK_CH_474_bonuscard_primary_gunfighter" e' o cartao "Primary Gunfighter" (o
		-- bonuscard_ e' o tipo do desafio, nao o nome).
		name = string.gsub(name, "^bonuscard_", "")
		name = string.gsub(name, "_", " ")
		-- "prestige1" -> "Prestige 1".
		name = string.gsub(name, "(%a)(%d)", "%1 %2")
		local words = {}
		for word in string.gmatch(name, "%S+") do
			words[#words + 1] = string.upper(string.sub(word, 1, 1)) .. string.lower(string.sub(word, 2))
		end
		name = table.concat(words, " ")
		if name ~= "" then return name end
		return fallback
	end
	return text
end

-- The pane (the big card and the name under it) for one background id: the preview art, the card's
-- name and retail's description. IX.setupEmblemBackgrounds calls it for the card it just drew, and the
-- screen's own set_default_background_information handlers go through it as well.
-- NOT RETAIL (2026-12-14): o desafio do cartao no formato do painel stock. O retail
-- (EmblemBackgroundSelector.lua:398-470) le a linha do desafio em mp/statsmilestonesN.csv e usa a
-- meta da linha do tier ATUAL: a barra stock (CoD.ChallengeProgressBar, "Progress" + "valor/meta") e
-- o texto de tier (`tierDescText`, "Tier X of Y...") ja' existem no menu que a tela cria. O valor
-- vem do engine quando ele conhece o cartao (`currChallengeStatValue`) e, quando nao, do perfil pela
-- estatistica da tabela gerada. As metas de todos os tiers vem de IX.EMBLEM_CARD_TIERS (gerada dos
-- CSVs): o cartao so' lista a chave no ultimo tier, e as linhas anteriores dao' a meta do tier atual
-- ("24 / 25", tier 1 de 5 -- a captura do retail).
IX.emblemCardTierMap = function()
	if IX.emblemTierMap == nil then
		IX.emblemTierMap = {}
		for line in string.gmatch(IX.EMBLEM_CARD_TIERS or "", "[^\r\n]+") do
			local key, spec = string.match(line, "^([^=]+)=(.*)$")
			if key ~= nil and spec ~= nil then
				local goals = {}
				for goal in string.gmatch(spec, "%S+") do
					local value = tonumber(goal)
					if value ~= nil then goals[#goals + 1] = value end
				end
				if #goals > 0 then
					IX.emblemTierMap[key] = goals
					IX.emblemTierMap[string.upper(key)] = goals
				end
			end
		end
	end
	return IX.emblemTierMap
end

IX.emblemCardChallengeProgress = function(controller, id)
	if id == nil or id < 0 then return nil end
	local key = IX.emblemCardKey(controller, id)
	local value, target, tier, maxTier = nil, nil, nil, nil
	local engine = IX.emblemCardEngineInfo(controller, id)
	if engine ~= nil then
		local engineValue = tonumber(engine.currChallengeStatValue)
		if engineValue ~= nil and engineValue >= 0 then value = engineValue end
		target = tonumber(engine.challengeMaxValue)
	end
	local info = nil
	if key ~= nil then
		local map = IX.emblemChallengeInfoMap()
		info = map[key] or map[string.upper(tostring(key))]
	end
	if value == nil and info ~= nil then value = IX.emblemStatValue(controller, info) end
	-- NOT RETAIL (diagnostico 2026-12-15): nos cartoes de gametype a barra sai do mesmo par
	-- estatistica/meta para todos os modos (o CSV repete `gamemode|SCORE` nas 8 linhas). O valor por
	-- modo so' pode vir do engine (`currChallengeStatValue`, com o itemIndex do modo). Uma linha por
	-- id mostra de onde veio o valor, para separar "o engine nao sabe" de "a estatistica e' generica".
	if info ~= nil and info.group == "gamemode" then
		if IX.emblemGamemodeProgressSeen == nil then IX.emblemGamemodeProgressSeen = {} end
		if not IX.emblemGamemodeProgressSeen[id] then
			IX.emblemGamemodeProgressSeen[id] = true
			local engineValue = nil
			if engine ~= nil then engineValue = tonumber(engine.currChallengeStatValue) end
			log("EMBLEM: gamemode id " .. tostring(id) .. " chave " .. tostring(key) .. " engine " ..
				tostring(engineValue) .. " valor " .. tostring(value))
		end
	end
	local goals = nil
	if key ~= nil then
		local tiers = IX.emblemCardTierMap()
		goals = tiers[key] or tiers[string.upper(tostring(key))]
	end
	if goals ~= nil and value ~= nil then
		maxTier = #goals
		for i = 1, maxTier do
			if value < goals[i] then
				target = goals[i]
				tier = i
				break
			end
		end
		if tier == nil then
			tier = maxTier
			target = goals[maxTier]
		end
	end
	if target == nil and info ~= nil then target = tonumber(info.target) end
	if target == nil or target <= 0 then return nil end
	value = value or 0
	return value, target, value >= target, tier, maxTier
end

-- A barra e o texto de tier stock do painel. O retail so' mostra a barra com a escolha disponivel e
-- a meta maior que 1 (EmblemBackgroundSelector.lua:149-154), e o texto de tier quando o desafio tem
-- tiers (:155-161, MENU_CHALLENGE_TIER_DESC com o tier atual e o ultimo). Sem dados os dois ficam
-- escondidos. A barra customizada dos rounds anteriores sai: `uncChallengeBar` so' e' escondida.
IX.emblemChallengeBarUpdate = function(menu, controller, id)
	if menu == nil then return end
	if menu.uncChallengeBar ~= nil then menu.uncChallengeBar:hide() end
	local value, target, done, tier, maxTier = nil, nil, false, nil, nil
	if id ~= nil and id >= 0 then
		value, target, done, tier, maxTier = IX.emblemCardChallengeProgress(controller, id)
	end
	if menu.progressBar ~= nil then
		if value == nil or target == nil or target <= 1 or done or
			type(menu.progressBar.update) ~= "function" then
			menu.progressBar:hide()
		else
			menu.progressBar:update(value, target)
			menu.progressBar:show()
		end
	end
	if menu.tierDescText ~= nil then
		local text = nil
		if tier ~= nil and maxTier ~= nil and maxTier > 1 and not done then
			text = IX.emblemLocalizeText("MENU_CHALLENGE_TIER_DESC", tier, maxTier, maxTier)
			if text == nil then
				text = "Tier " .. tostring(tier) .. " of " .. tostring(maxTier) ..
					". Complete Tier " .. tostring(maxTier) .. " to unlock this Calling Card."
			end
		end
		if text ~= nil then
			menu.tierDescText:setText(text)
			menu.tierDescText:show()
		else
			menu.tierDescText:hide()
		end
	end
end

IX.emblemInfoUpdate = function(menu, controller, id)
	if menu == nil or menu.challengeName == nil then return end
	if id == nil or id < 0 then
		menu.challengeName:setText("")
		if menu.challengeDesc ~= nil then menu.challengeDesc:setText("") end
		IX.emblemChallengeBarUpdate(menu, controller, nil)
		IX.emblemPreviewUpdate(menu, controller, nil)
		return
	end
	local key = UIExpression.TableLookup(controller, "mp/emblemsOrBackings.csv", 0, "background", 1, id, 4)
	local shown = emblemDisplayText(key, "")
	-- NOT RETAIL (2026-12-15): os cartoes de GAME MODES dos CSVs repetem o nome ("Veteran" nas 8
	-- linhas de SCORE, "Superior" nas 13 de TOP3). O nome do modo que vem do gametypestable e' o
	-- unico texto original que separa um cartao do outro, entao ele entra depois do nome. Nome sem
	-- modo (os outros cartoes) fica como esta'.
	local modeName = IX.emblemCardGametypeName(key)
	if modeName ~= nil and modeName ~= "" then
		shown = tostring(shown) .. ": " .. tostring(modeName)
	end
	menu.challengeName:setText(shown)
	IX.emblemPreviewUpdate(menu, controller, id)
	local plevel = tonumber(UIExpression.TableLookup(controller, "mp/emblemsOrBackings.csv", 0, "background", 1, id, 7)) or 0
	-- O progresso do painel, uma vez: a meta do tier atual entra na descricao (o texto do retail) e
	-- a barra/texto de tier stock sao atualizados no fim.
	local value, target, done, tier, maxTier = IX.emblemCardChallengeProgress(controller, id)
	local desc = nil
	if menu.challengeDesc ~= nil then
		-- 1) a descricao do desafio que premia o cartao (dados originais); 2) uma chave <cartao>_DESC,
		-- se o localize tiver uma; 3) o unlock de prestigio; 4) o texto stock.
		desc = IX.emblemChallengeDescription(key, shown, target)
		if desc == nil and key ~= nil and tostring(key) ~= "" then
			local descKey = tostring(key) .. "_DESC"
			desc = IX.emblemLocalizeText(descKey)
			if desc == nil then desc = IX.emblemLocalizeText(string.upper(descKey)) end
		end
		if desc == nil and plevel > 0 then
			desc = IX.emblemLocalizeText("CLASS_PRESTIGE_UNLOCK_DESC", plevel)
			if desc == nil then desc = "Unlocks at Prestige " .. tostring(plevel) .. "." end
		end
		if desc == nil then desc = emblemDisplayText("EM_DEFAULT_BACKGROUND_DESC", "Default Calling Card.") end
		menu.challengeDesc:setText(desc)
	end
	-- NOT RETAIL (diagnostico): uma linha por cartao (id, chave, nome e descricao que a tela mostrou);
	-- e' o que deixa comparar tudo com os arquivos do jogo.
	IX.emblemNameSeen = IX.emblemNameSeen or {}
	if not IX.emblemNameSeen[id] then
		IX.emblemNameSeen[id] = true
		IX.emblemNameLogs = (IX.emblemNameLogs or 0) + 1
		if IX.emblemNameLogs <= 160 then
			log("[emblem] card id=" .. tostring(id) .. " key=" .. tostring(key) .. " name=" .. tostring(shown)
				.. " desc=" .. tostring(desc))
		end
	end
	if menu.tierDescText ~= nil then menu.tierDescText:hide() end
	if menu.progressBar ~= nil then menu.progressBar:hide() end
	IX.emblemChallengeBarUpdate(menu, controller, id)
end

-- The stock screen (ui_mp/T6/EmblemBackgroundSelector.lua) is loaded when the menu is created, i.e.
-- AFTER this file, so patching at load time found CoD.EmblemBackgroundSelector nil. It is retried from
-- IX.setupEmblemBackgrounds, keyed on the table identity: loading the screen's file again replaces
-- CoD.EmblemBackgroundSelector, and the patches have to go onto the new table.
-- O seletor aberto pelo SHOWCASE do Career (CoD.CRCareer.ShowcaseButtonAction) carrega
-- `menu.CRMode = true` e `menu.CRCurrentBgIndex` (o slot). A grade recebe o tab, nao o menu, entao o
-- menu e' encontrado subindo pelos pais.
IX.selectorInCareerMode = function(tab)
	local node = tab
	for _ = 1, 8 do
		if node == nil then return false end
		local name = nil
		pcall(function() name = node.menuName end)
		if name == "EmblemBackgroundSelector" then return node.CRMode == true end
		local parent = nil
		pcall(function() parent = node:getParent() end)
		node = parent
	end
	return false
end

-- Tabelas geradas FORA do jogo por tools/lui/server_browser/gen_card_challenges.py:
-- IX.EMBLEM_CARD_FREE lista os cartoes que ja' nascem abertos (familia "dlc" do catalogo: DLC,
-- battle pass e Elite) e IX.EMBLEM_CARD_CHALLENGE_INFO da' o desafio de cada cartao
-- (grupo|estatistica|meta|tier), tirado das linhas de mp/statsmilestones1..4.csv.
IX.emblemCardFreeSet = function()
	if IX.emblemFreeSet == nil then
		IX.emblemFreeSet = {}
		for line in string.gmatch(IX.EMBLEM_CARD_FREE or "", "[^\r\n]+") do
			local key = string.match(line, "^([^=]+)=")
			if key ~= nil then
				IX.emblemFreeSet[key] = true
				IX.emblemFreeSet[string.upper(key)] = true
			end
		end
	end
	return IX.emblemFreeSet
end

IX.emblemChallengeInfoMap = function()
	if IX.emblemChallengeInfo == nil then
		IX.emblemChallengeInfo = {}
		for line in string.gmatch(IX.EMBLEM_CARD_CHALLENGE_INFO or "", "[^\r\n]+") do
			local key, spec = string.match(line, "^([^=]+)=(.*)$")
			if key ~= nil and spec ~= nil then
				local group, stat, target, tier = string.match(spec, "^([^|]*)|([^|]*)|([^|]*)|(.*)$")
				if stat ~= nil then
					local info = {group = group, stat = stat, target = tonumber(target),
						tier = tonumber(tier)}
					IX.emblemChallengeInfo[key] = info
					IX.emblemChallengeInfo[string.upper(key)] = info
				end
			end
		end
	end
	return IX.emblemChallengeInfo
end

-- A chave do cartao no catalogo (coluna 4).
IX.emblemCardKey = function(controller, id)
	local key = UIExpression.TableLookup(controller or 0, "mp/emblemsOrBackings.csv",
		0, "background", 1, id, 4)
	if key == nil or key == "" then return nil end
	return key
end

-- NOT RETAIL (2026-12-14): a coluna 9 do catalogo ("dlc", "general", "prestige", ...) diz de que
-- familia o cartao e'. DLC, battle pass e Elite ficam todos em "dlc"; o default esta' em "none".
IX.emblemCardCategory = function(controller, id)
	local category = UIExpression.TableLookup(controller or 0, "mp/emblemsOrBackings.csv",
		0, "background", 1, id, 9)
	if category == nil or category == "" then return nil end
	return string.lower(category)
end

-- Cartoes que ja' nascem desbloqueados: o default (id 0 e a copia da aba GENERAL) e os de DLC,
-- battle pass e Elite. A lista veio do catalogo; a chave e a coluna 9 ficam como segunda resposta.
-- O default e' a chave EM_BG_DEFAULT ("Hexed"); ele aparece em duas linhas do catalogo, id 0 em
-- "none" e id 1 em "general", e o jogador sem cartao escolhido usa esse mesmo cartao.
IX.emblemCardFree = function(controller, id)
	if id == 0 then return true end
	local key = IX.emblemCardKey(controller, id)
	if key ~= nil and string.upper(tostring(key)) == "EM_BG_DEFAULT" then return true end
	if key ~= nil then
		local free = IX.emblemCardFreeSet()
		if free[key] or free[string.upper(tostring(key))] then return true end
	end
	local category = IX.emblemCardCategory(controller, id)
	return category == "dlc" or category == "none"
end



-- NOT RETAIL (2026-12-14): o unlock-all dos calling cards saiu. O cartao so' entra no Select quando
-- foi ganho: o que esta' no perfil (para poder continuar usando, e porque o stock grava o cartao do
-- perfil na troca) ou o desafio cumprido. O desafio vem de IX.EMBLEM_CARD_CHALLENGE_INFO (gerada dos
-- statsmilestones originais) e o progresso do perfil. A tabela de desafios do engine NAO serve: no
-- log de 2026-12-14 as 576 entradas devolveram a mesma linha 1, tabela 0, stat "challenges", meta 0.
-- NOT RETAIL (2026-12-14): o desafio do cartao pelo engine, quando ele tem a entrada. A tabela do
-- engine (s_emblemChallengeTable) agora e' montada no seam a partir dos statsmilestones e do
-- catalogo, entao a linha do desafio, o item e o progresso vem do mesmo caminho do retail.
-- nil = o engine nao conhece este cartao.
-- A tabela do engine para o cartao: {challengeRow, tableNum, challengeType, itemIndex, isLocked,
-- currChallengeStatValue, currentChallengeRow, challengeMaxValue}. nil quando o engine nao conhece o
-- cartao (ou o binding falha). O erro fica no log uma vez por id: no teste de 2026-12-14 nenhuma linha
-- "engine ->" saiu, entao o campo pode ser a causa e o log tem de dizer qual e'.
IX.emblemCardEngineInfo = function(controller, id)
	local binding = Engine.GetChallengeInfoByEmblemOrBackingId
	local ok, result = pcall(function() return binding(controller or 0, id, 0) end)
	if not ok then
		IX.emblemEngineErrorLog = IX.emblemEngineErrorLog or {}
		if not IX.emblemEngineErrorLog[id] then
			IX.emblemEngineErrorLog[id] = true
			log("EMBLEM: engine id " .. tostring(id) .. " falhou (" .. type(binding) .. "): " ..
				tostring(result))
		end
		return nil
	end
	return result and result[1] or nil
end

IX.emblemCardEngineUnlocked = function(controller, id)
	local info = IX.emblemCardEngineInfo(controller, id)
	if info == nil then return nil end
	return info.isLocked == 0
end

IX.emblemCardChallengeUnlocked = function(controller, id)
	local key = IX.emblemCardKey(controller, id)
	if key == nil then return false end
	-- Primeiro o engine: e' o desafio de verdade, com o progresso do buffer de stats do perfil.
	local engine = IX.emblemCardEngineUnlocked(controller, id)
	if engine ~= nil then
		IX.emblemChallengeLog = IX.emblemChallengeLog or {}
		if not IX.emblemChallengeLog[id] then
			IX.emblemChallengeLog[id] = true
			log("EMBLEM: cartao id " .. tostring(id) .. " (" .. tostring(key) ..
				") engine -> " .. (engine and "ganho" or "bloqueado"))
		end
		return engine
	end
	-- Sem entrada no engine: a tabela gerada dos CSVs + a estatistica do perfil.
	local map = IX.emblemChallengeInfoMap()
	local info = map[key] or map[string.upper(tostring(key))]
	local done = false
	local value, statName = nil, nil
	if info ~= nil then
		value, statName = IX.emblemStatValue(controller, info)
		local target = tonumber(info.target)
		if value ~= nil and target ~= nil and target > 0 and value >= target then done = true end
	end
	IX.emblemChallengeLog = IX.emblemChallengeLog or {}
	if not IX.emblemChallengeLog[id] then
		IX.emblemChallengeLog[id] = true
		if info == nil then
			log("EMBLEM: cartao id " .. tostring(id) .. " (" .. tostring(key) ..
				") sem desafio na tabela -> bloqueado")
		else
			log("EMBLEM: cartao id " .. tostring(id) .. " (" .. tostring(key) .. ") stat " ..
				tostring(statName or info.stat) .. " valor " .. tostring(value) .. " meta " ..
				tostring(info.target) .. (done and " -> ganho" or " -> bloqueado"))
		end
	end
	return done
end

-- NOT RETAIL (2026-12-14): diagnostico, uma vez por sessao. Loga RANK, PLEVEL e RANKXP (provam que o
-- perfil esta' sendo lido) e quantos dos 576 cartoes tem desafio na tabela, com o progresso dos 12
-- primeiros que tem.
IX.emblemLogProfileStats = function(controller)
	if IX.emblemStatsLogged then return end
	IX.emblemStatsLogged = true
	local list = IX.emblemProfileStats(controller)
	if list == nil then
		log("EMBLEM: perfil sem PlayerStatsList")
	else
		local names = { "RANK", "PLEVEL", "RANKXP", "kills", "wins" }
		for i = 1, #names do
			local slot = list[names[i]]
			local value = nil
			if slot ~= nil and slot.StatValue ~= nil then
				local ok, read = pcall(slot.StatValue.get, slot.StatValue)
				if ok then value = read end
			end
			log("EMBLEM stat: " .. names[i] .. "=" .. tostring(value))
		end
	end
	local map = IX.emblemChallengeInfoMap()
	local covered, shown = 0, 0
	for id = 0, 575 do
		local key = IX.emblemCardKey(controller, id)
		local info = nil
		if key ~= nil then info = map[key] or map[string.upper(tostring(key))] end
		if info ~= nil then
			covered = covered + 1
			if shown < 12 and list ~= nil then
				shown = shown + 1
				local value = IX.emblemStatValue(controller, info)
				log("EMBLEM tabela: id " .. tostring(id) .. " chave " .. tostring(key) .. " stat " ..
					tostring(info.stat) .. " valor " .. tostring(value) .. " meta " .. tostring(info.target))
			end
		end
	end
	log("EMBLEM: desafios na tabela do jogo para " .. tostring(covered) .. " de 576 cartoes")
end

-- NOT RETAIL (2026-12-14): o cartao liberado, para o cadeado da grade e o Select. Liberado = o
-- default/DLC, o cartao que ja' esta' no perfil (para continuar usando) ou o desafio cumprido.
-- NOT RETAIL (2026-12-15): unlock-all opens every card, as it opens weapons and challenge camos
-- (Engine.AreAllItemsUnlocked: the UNC LOBBY's UNLOCK ALL, or local play / system link without UNC). With the earned
-- profile the challenge below decides.
IX.emblemUnlockAll = function(controller)
	if type(Engine.AreAllItemsUnlocked) ~= "function" then return false end
	local ok, value = pcall(Engine.AreAllItemsUnlocked, controller or 0)
	return ok and value == true
end

IX.emblemCardUnlocked = function(controller, id)
	if id == nil or id < 0 then return false end
	if IX.emblemCardFree(controller, id) then return true end
	if IX.emblemUnlockAll(controller) then return true end
	local current = nil
	if type(Engine.GetEmblemBackgroundId) == "function" then
		local ok, value = pcall(Engine.GetEmblemBackgroundId, controller or 0)
		if ok then current = tonumber(value) end
	end
	if current ~= nil and current == id then return true end
	return IX.emblemCardChallengeUnlocked(controller, id) and true or false
end

IX.emblemCardSelectable = function(controller, id)
	return IX.emblemCardUnlocked(controller, id)
end

IX.installEmblemInfo = function()
	local screen = CoD.EmblemBackgroundSelector
	if screen == nil or IX.emblemInfoScreen == screen then return end
	IX.emblemInfoScreen = screen
	screen.SetDefaultBackgroundInformation = function(menu, event)
		local tab = event and event.tab
		local controller = (event and event.controller) or 0
		if tab == nil or tab.filterId == nil then return end
		IX.emblemInfoUpdate(menu, controller,
			Engine.GetEmblemFilterBGId(controller, tab.filterId, tab.selectedBackgroundIndex))
	end
	-- NOT RETAIL (2026-12-15): o painel stock, quando o engine conhece o desafio, escreve o nome da
	-- linha do CSV ("Veteran" nas 8 chaves de SCORE). Este embrulho mantem o texto do stock e acrescenta
	-- o modo, com o mesmo nome que o retail poe no argumento &&2 (Engine.GetGametypeName do item).
	local stockSetBackgroundInformation = screen.SetBackgroundInformation
	if type(stockSetBackgroundInformation) == "function" then
		screen.SetBackgroundInformation = function(menu, event)
			stockSetBackgroundInformation(menu, event)
			local info = event and event.challengeInfo
			if info == nil or info.challengeType ~= CoD.MILESTONE_GAMEMODE then return end
			if menu == nil or menu.challengeName == nil then return end
			local modeName = nil
			pcall(function()
				modeName = Engine.Localize("MPUI_" .. tostring(Engine.GetGametypeName(info.itemIndex)))
			end)
			if modeName == nil or modeName == "" or string.find(tostring(modeName), "MPUI_", 1, true) ~= nil then
				return
			end
			local name = tostring(info.challengeName or "")
			if name == "" or string.find(name, tostring(modeName), 1, true) ~= nil then return end
			menu.challengeName:setText(name .. ": " .. tostring(modeName))
		end
	end
	-- NOT RETAIL (2026-12-03): whether a card may be picked. The stock test is
	-- UIExpression.EmblemBackgroundIsLocked (EmblemBackgroundSelector.lua:527), i.e.
	-- BG_EmblemsIsBackgroundLocked (00834890), which reads the engine's EMBLEMSET. This client builds its
	-- catalogue in the LUI seam (lui_cod_mp_seam_client.cpp), so that set is null and the expression
	-- answers 1 for EVERY card: the screen dispatched hide_select_button, isCurrentChoiceAvailable stayed
	-- false, no Select prompt was drawn and BackgroundSelected did nothing -- no card was selectable.
	-- Offline nothing is locked, so the unlocked branch of the stock function (:536-548) is taken for
	-- every card: show the prompt and store the pick (retail sends the same command there).
	screen.SelectButtonVisibility = function(tab, controller, id)
		if tab == nil or tab.dispatchEventToParent == nil then return end
		if id == nil or id < 0 then return end
		if not IX.emblemCardSelectable(controller, id) then
			IX.emblemBlockedLog = IX.emblemBlockedLog or {}
			if not IX.emblemBlockedLog[id] then
				IX.emblemBlockedLog[id] = true
				log("EMBLEM: cartao id " .. tostring(id) .. " bloqueado (desafio nao cumprido) -> sem Select")
			end
			tab:dispatchEventToParent({name = "hide_select_button", controller = controller})
			return
		end
		-- Confirma no log qual id ficou selecionavel (uma vez por id).
		IX.emblemSelectLog = IX.emblemSelectLog or {}
		if not IX.emblemSelectLog[id] then
			IX.emblemSelectLog[id] = true
			log("EMBLEM: cartao id " .. tostring(id) .. " selecionavel (categoria " ..
				tostring(IX.emblemCardCategory(controller, id)) .. ")")
		end
		tab:dispatchEventToParent({name = "show_select_button", controller = controller,
			promptString = Engine.Localize("MENU_SELECT")})
		-- O stock grava o cartao do PERFIL aqui, no caminho do BARRACKS. No seletor aberto pelo
		-- SHOWCASE (menu.CRMode) o cartao gravado e' o do slot e quem grava e'
		-- CoD.CRCareer.SetBackgroundID, no select: aqui o comando trocaria o cartao do Barracks (e o
		-- slot 1, que e' o mesmo cartao) so' por passar o ponteiro.
		if not IX.selectorInCareerMode(tab) then
			Engine.ExecNow(controller, "emblemSelectBackground " .. tostring(id))
		end
	end
	-- The menu registers this handler at creation (EmblemBackgroundSelector.lua:46) and
	-- registerEventHandler stores the function value it sees then: replacing the table field afterwards
	-- does not reach that copy. The original handler does re-read
	-- CoD.EmblemBackgroundSelector.GetDefaultBackgroundName each time it runs, so the name is fixed there
	-- as well.
	screen.GetDefaultBackgroundName = function(controller, id)
		local key = UIExpression.TableLookup(controller, "mp/emblemsOrBackings.csv", 0, "background", 1, id, 4)
		if key == nil or key == "" then return key end
		return emblemDisplayText(key, key)
	end
end
IX.installEmblemInfo()

-- ---------------------------------------------------------------------------------------------------------
-- EMBLEM EDITOR / ICON SELECTOR. The stock screen (ui_mp/T6/EmblemEditorIconSelector.lua) draws its 5 x 5
-- page with the UIElement method setupEmblemIcons (t6mp 004e8470), which this client still traps ("drawing
-- nothing"). The method's C body (lui_element_hud.cpp) calls CoD.uncSetupEmblemIcons, published below.
-- Each cell is one icon of the tab: the id comes from UIExpression.EmblemFilterIconID (the expression the
-- screen itself uses), the art from the icon's material name (Engine.GetEmblemIconMaterialName, a NOT RETAIL
-- seam: LUI's RegisterMaterial only resolves materials), nearly transparent while it is locked and full white
-- otherwise (retail does not tint the unselected ones; the selection is marked by the frame only). The page
-- geometry is the screen's own: its grid constants and rows/columns per page.
-- The localised name of an icon, from the same catalogue the screen reads (column 4 is the
-- localisation key: "Kiss" is EM_KISS). nil when the row or the key is missing.
local function emblemIconName(controller, id)
	local key = UIExpression.TableLookup(controller, "mp/emblemsOrBackings.csv", 0, "icon", 1, id, 4)
	if key == nil or key == "" then return nil end
	return Engine.Localize(key)
end

local function emblemIconCell(parent, controller, id, index, selectedIndex, left, right, top, bottom)
	local cell = LUI.UIElement.new()
	cell:setLeftRight(true, false, left, right)
	cell:setTopBottom(true, false, top, bottom)
	-- The plate behind the icon. The C draw this replaces (setupEmblemIcons, 004e8470) fills every cell
	-- with a dark tile and puts a light frame around the selected one; emblemQuad is this file's solid
	-- fill (a UIImage with no material draws white and setRGB tints it), so the plate needs no material
	-- name of its own. The frame is two pixels, drawn under the tile so only its edge shows.
	local tileW = right - left
	local tileH = bottom - top
	if index == selectedIndex then
		emblemQuad(cell, 0.9, 0.9, 0.9, tileW, tileH, -2, -2, tileW + 2, tileH + 2)
	end
	emblemQuad(cell, 0.157, 0.157, 0.157, tileW, tileH, 0, 0, tileW, tileH)
	local image = LUI.UIImage.new()
	image:setLeftRight(true, true, 0, 0)
	image:setTopBottom(true, true, 0, 0)
	-- The set's icons are images and RegisterMaterial only resolves materials, so the engine builds
	-- one material per icon (Engine.GetEmblemIconMaterial). The name lookup stays as a fallback.
	local material = nil
	if Engine.GetEmblemIconMaterial ~= nil then material = Engine.GetEmblemIconMaterial(id) end
	if material == nil then
		local materialName = Engine.GetEmblemIconMaterialName(id)
		if materialName ~= nil and materialName ~= "" then material = RegisterMaterial(materialName) end
	end
	local hasArt = material ~= nil and material ~= 0
	if hasArt then image:setImage(material) end
	if Engine.EmblemIconIsLocked(controller, id) then
		image:setAlpha(0.3)
	end
	cell:addElement(image)
	-- The name tag the current cell carries in the original screen: a dark plate in the tile's
	-- bottom-left corner with the icon's localised name in white over it (the reference shows
	-- "Kiss" there). Only the selected cell has one, so the tile itself stays the marker for the
	-- rest of the page. Its width follows the name (the small font is about 5 px a character).
	if index == selectedIndex then
		local name = emblemIconName(controller, id)
		if name ~= nil and name ~= "" then
			local tagH = 14
			local tagW = math.min(tileW - 4, 8 + #name * 5)
			local tagTop = tileH - tagH - 2
			emblemQuad(cell, 0, 0, 0, tileW, tileH, 2, tagTop, 2 + tagW, tileH - 2)
			local label = LUI.UIText.new()
			label:setLeftRight(true, false, 5, 5 + tagW)
			label:setTopBottom(true, false, tagTop, tileH - 2)
			label:setFont(CoD.fonts.ExtraSmall or CoD.fonts.Default)
			label:setAlignment(LUI.Alignment.Left)
			label:setText(name)
			cell:addElement(label)
		end
	end
	parent:addElement(cell)
	return cell, hasArt
end

-- NOT RETAIL (2026-12-07): the Select prompt of the icon selector, the same fix the calling cards
-- screen already carries. The stock SelectButtonVisibility (EmblemEditorIconSelector.lua:584) asks
-- Engine.EmblemIconIsLocked (BG_EmblemsIsIconLocked, 00834400) and, when it answers true, dispatches
-- hide_select_button -> HideSelectButton -> removeSelectButton(), which also removes the button the menu
-- created at startup (addSelectButton, :34): the whole screen was left with only Back. Offline there is no
-- stats store and rank 0, so the set's unlockLevel / unlockPLevel lock the catalogue's icons (the same
-- reason BG_UnlockablesEmblemLockedByChallenge now answers "not locked" without stats), and nothing could
-- be picked. The engine's answer is still read and logged next to the id, so the test shows what the set
-- says; the prompt is shown in every case, because the catalogue's icons are the only choices here.
-- Keyed on the table identity for the same reason as installEmblemInfo: the screen's file is loaded after
-- this one, and the method is looked up through CoD.EmblemEditorIconSelector at every call.
IX.installEmblemIconSelector = function()
	local screen = CoD.EmblemEditorIconSelector
	if screen == nil or IX.emblemIconSelectScreen == screen then return end
	IX.emblemIconSelectScreen = screen
	screen.SelectButtonVisibility = function(tab, controller, id)
		if tab == nil or tab.dispatchEventToParent == nil then return end
		local locked = false
		if Engine.EmblemIconIsLocked ~= nil and id ~= nil then
			locked = Engine.EmblemIconIsLocked(controller, id) and true or false
		end
		log("EMBLEM: select do icone id " .. tostring(id) .. " bloqueado=" .. tostring(locked) .. " -> Select mostrado (offline)")
		-- Stock stores the icon the editor will apply (emblemSetSelectedLayerIconId, ui_emblem.cpp:1615).
		Engine.ExecNow(controller, "emblemSetSelectedLayerIconId " .. tostring(id or -1))
		tab:dispatchEventToParent({name = "show_select_button", controller = controller,
			promptString = Engine.Localize("MENU_SELECT")})
	end
end

IX.setupEmblemIcons = function(tab, controller, selectedIndex, filterId, startRow, endRow)
	-- Only the cells this builder added go: the tab also carries the gamepad repeaters.
	local cells = tab.uncEmblemIconCells
	if cells ~= nil then
		for i = 1, #cells do tab:removeElement(cells[i]) end
	end
	cells = {}
	tab.uncEmblemIconCells = cells
	IX.installEmblemIconSelector()
	-- The stock screen sets actualTotalIcons before calling this (EmblemEditorIconSelector.lua:610), but
	-- the field is its own copy of the filter count: read the expression directly when it is missing.
	local count = tab.actualTotalIcons or 0
	if count <= 0 and filterId ~= nil then count = tonumber(UIExpression.EmblemFilterCount(controller, 0, filterId)) or 0 end
	if count <= 0 then return end
	local spec = CoD.EmblemEditorIconSelector
	local rows = spec.IconRowsPerPage
	local cols = spec.IconColumnsPerPage
	local cellW = spec.GridWidth / cols
	local cellH = (spec.GridHeight - (CoD.textSize.Default + 10)) / rows
	local pad = 4
	local missingArt = 0
	-- Same paging rule as the calling cards: the stock screen hands absolute rows, clamped to the tab.
	local lastPageRow = math.max(math.ceil(count / cols) - rows, 0)
	local firstRow = math.min(math.max(startRow or 0, 0), lastPageRow)
	local lastRow = math.min(endRow or (firstRow + rows), firstRow + rows)
	for row = firstRow, lastRow - 1 do
		for col = 0, cols - 1 do
			local index = row * cols + col
			if index < count then
				local id = UIExpression.EmblemFilterIconID(controller, 0, filterId, index)
				if id ~= nil and id >= 0 then
					local top = (row - firstRow) * cellH
					local cell, hasArt = emblemIconCell(tab, controller, id, index, selectedIndex,
						col * cellW + pad, (col + 1) * cellW - pad, top + pad, top + cellH - pad)
					cells[#cells + 1] = cell
					if not hasArt then missingArt = missingArt + 1 end
				end
			end
		end
	end
	-- NOT RETAIL (2026-12-07): the pointer. The stock C draw (004e8470) made every cell its own mouse
	-- target and dispatched selection_changed / selection_clicked from it; the Lua cells are plain images,
	-- so the tab hit-tests the page here, the way the calling cards grid does. Without it nothing could ever
	-- move the selection with the mouse, and the Select prompt could never be enabled. Registered once per
	-- tab: the builder runs again on every page shift and on every selected cell.
	if not tab.uncEmblemIconMouse then
		tab.uncEmblemIconMouse = true
		if tab.setHandleMouse ~= nil then tab:setHandleMouse(true) end
		-- mousemove carries designX / designY, leftmouseup carries x / y (the names the client's C sends).
		local function point(event)
			local x = event.designX
			local y = event.designY
			if x == nil then x = event.x end
			if y == nil then y = event.y end
			return x, y
		end
		local function indexAt(element, event)
			local grid = element.uncEmblemIconGrid
			if grid == nil or event == nil then return nil end
			local x, y = point(event)
			if x == nil or y == nil then return nil end
			local left, top, right, bottom = element:getRect()
			if left == nil or top == nil or right == nil or bottom == nil then return nil end
			local px = x - left
			local py = y - top
			if px < 0 or py < 0 or px >= (right - left) or py >= (bottom - top) then return nil end
			local col = math.floor(px / grid.cellW)
			local row = math.floor(py / grid.cellH)
			-- Rows outside the page (the footer strip and the gap under it) are not cells.
			if col < 0 or col >= grid.cols or row < 0 or row >= grid.rows then return nil end
			local index = (grid.firstRow + row) * grid.cols + col
			if index < 0 or index >= grid.count then return nil end
			return index
		end
		tab:registerEventHandler("mousemove", function(element, event)
			local index = indexAt(element, event)
			if index ~= nil and index ~= element.uncEmblemIconSelected then
				element.uncEmblemIconSelected = index
				element:processEvent({name = "selection_changed", controller = element.uncEmblemIconController, iconIndex = index})
			end
		end)
		local function iconClicked(element, event)
			if event == nil then return end
			if event.button ~= nil and event.button ~= "left" then return end
			local index = indexAt(element, event)
			if index == nil then return end
			-- Retail re-selects on every click: no "already clicked this cell" guard, so a click always
			-- reaches the screen's SelectionClicked -> select_button_pressed -> IconSelected.
			element:processEvent({name = "selection_clicked", controller = element.uncEmblemIconController, iconIndex = index})
		end
		tab:registerEventHandler("mouseup", iconClicked)
		tab:registerEventHandler("leftmouseup", iconClicked)
	end
	tab.uncEmblemIconController = controller
	tab.uncEmblemIconSelected = selectedIndex
	tab.uncEmblemIconGrid = {firstRow = firstRow, rows = math.max(lastRow - firstRow, 1), cols = cols,
		count = count, cellW = cellW, cellH = cellH}
	-- The footer the C draw carried under the page ("Showing 6 of 61"): the selected icon's 1-based
	-- position in the tab and the tab's own count, centred in the strip the cell height already leaves
	-- below the rows (see cellH above).
	local footerY = rows * cellH
	local footerH = CoD.textSize.ExtraSmall or CoD.textSize.Default
	local footerTop = footerY + (CoD.textSize.Default + 10 - footerH) / 2
	local footer = LUI.UIText.new()
	footer:setLeftRight(true, true, 0, 0)
	footer:setTopBottom(true, false, footerTop, footerTop + footerH)
	footer:setFont(CoD.fonts.ExtraSmall or CoD.fonts.Default)
	footer:setAlignment(LUI.Alignment.Center)
	footer:setText(string.format("Showing %d of %d", (selectedIndex or 0) + 1, count))
	tab:addElement(footer)
	cells[#cells + 1] = footer
	-- TEMPORARIO (2026-12-07): the selected cell's id and lock state, next to how many cells came
	-- out without art, so a test can tell "no material from the seam" from "the texture draws nothing"
	-- and from "the Select button is hidden because the icon answers locked".
	local selectedId = -1
	if selectedIndex ~= nil and selectedIndex >= 0 then
		selectedId = UIExpression.EmblemFilterIconID(controller, 0, filterId, selectedIndex)
	end
	local selectedLocked = false
	if selectedId ~= nil and selectedId >= 0 and Engine.EmblemIconIsLocked ~= nil then
		selectedLocked = Engine.EmblemIconIsLocked(controller, selectedId) and true or false
	end
	log("EMBLEM: grade " .. tostring(firstRow) .. ".." .. tostring(lastRow) .. " de " .. tostring(count) .. " icones, celulas " .. tostring(#cells) .. ", sem arte " .. tostring(missingArt) .. ", selecionado id " .. tostring(selectedId) .. " bloqueado=" .. tostring(selectedLocked) .. ", rodape 'Showing " .. tostring((selectedIndex or 0) + 1) .. " of " .. tostring(count) .. "'")
end

CoD.uncSetupEmblemIcons = IX.setupEmblemIcons
log("EMBLEM: setupEmblemIcons = Lua grid builder")

-- NOT RETAIL (2026-12-03): the editor's real door. The stock Barracks does not open it:
-- CoD.Barracks.OpenEmblemEditorCarousel (barracks.lua:325) sets codtvRoot = "emblems" and opens CODTv
-- (barracks.lua:338-339), and the editor is only opened from a CODTv card (codtv.lua:257, codtv.lua:1052).
-- CODTv builds nothing until it receives the Lua event "fileshare_slots_available" (codtv.lua:2453); the
-- menu ends with Engine.Exec("fileshareGetSlots") and a lui_loader (codtv.lua:2516), and offline nothing
-- ever fires that event (LiveFileshare_GetSlots only marks the request dirty), so the screen spins forever
-- and the editor is unreachable. Open the editor directly instead, with the carousel info it expects, and
-- make Back go to the Barracks instead of the CODTv it no longer came from.
if CoD.Barracks ~= nil and CoD.Barracks.OpenEmblemEditorCarousel ~= nil then
	CoD.Barracks.OpenEmblemEditorCarousel = function(menu, event)
		local controller = (event and event.controller) or 0
		if CoD.perController[controller] ~= nil then
			CoD.perController[controller].codtvRoot = "emblems"
		end
		if CoD.CardCarousel and type(CoD.CardCarousel.GetCurrentCarouselInfo) == "function" and event and event.button then
			local okInfo, info = pcall(CoD.CardCarousel.GetCurrentCarouselInfo, event.button)
			if okInfo and info ~= nil then CoD.Barracks.CurrentCarouselInfo = info end
		end
		local popup
		local ok, err = pcall(function() popup = menu:openMenu("EmblemEditor", controller) end)
		if ok and popup ~= nil then
			menu:close()
			log("EMBLEM: EmblemEditor aberto direto do Barracks (sem CODTv)")
		else
			log("EMBLEM: EmblemEditor falhou: " .. tostring(err))
		end
		return true
	end
end
-- NOT RETAIL (2026-12-07): the editor's save choices never closed it offline. "Save and Apply to
-- Playercard" (SaveAndSetEmblem) and "Save" (SaveEmblem) close the popup and hand the emblem to a
-- Fileshare upload (Fileshare_BusyPopup with actionCommand emblemUploadToSlot ...), whose
-- "fileshare_upload_complete" never arrives in this client: there is no fileshare, so
-- CoD.EmblemEditor.UploadDone never runs its goBack and the editor stayed open - only Discard
-- (ExitEmblemEditor) left. Offline the emblem is the local profile (emblemEndEdit writes
-- players\t6r_emblem.dat), so both choices store it and leave the editor right away.
IX.installEmblemEditorSaveExit = function(controller)
	local screen = CoD.EmblemEditor
	if screen == nil or screen.uncSaveExits then return end
	screen.uncSaveExits = true
	local function leaveEditor(popup, event)
		local c = (event and event.controller) or controller or 0
		local editor = popup and popup.occludedMenu
		if popup ~= nil and type(popup.goBack) == "function" then
			pcall(function() popup:goBack(c) end)
		end
		CoD.EmblemEditor.CurrentCarouselInfo = nil
		-- The editor's goBack is CoD.EmblemEditor.GoBack: EmblemEditor.lua runs emblemEndEdit (which
		-- writes the local emblem file) and then CoD.Menu.goBack, so this is the whole exit.
		if editor ~= nil then pcall(function() editor:goBack(c) end) end
	end
	screen.SaveAndSetEmblem = function(popup, event)
		if popup ~= nil then leaveEditor(popup, event) end
	end
	screen.SaveEmblem = function(popup, event)
		if popup ~= nil then leaveEditor(popup, event) end
	end
	log("EMBLEM: save do editor fecha o editor (offline, sem fileshare)")
end

-- NOT RETAIL (2026-12-07): moving, rotating and flipping the layer. On PC the stock pane kept only
-- the wheel (EmblemEditor.lua EmblemPane_ScaleUpDown) and the move/rotate drags the on-screen text
-- promises were done by the retail C setupEmblem (004c8f20), which this client replaces with its own
-- draw callback. Nothing wrote emblemMove/emblemRotate from the pointer, so a layer could only be
-- scaled and recoloured. The pane gets the pointer here: drag with the left button moves the layer
-- (pos is a fraction of the pane, the unit the draw reads), drag with the right button rotates it
-- (angle in radians, what LUI_CustomDrawRectRot takes) and the stock F prompt already runs
-- emblemToggleFlip (the draw mirrors the quad for it).
IX.installEmblemEditorPaneMouse = function(menu, controller)
	local pane = nil
	if menu ~= nil then pane = menu.emblemPane end
	if pane == nil or pane.uncEmblemPaneMouse then return end
	pane.uncEmblemPaneMouse = true
	if pane.setHandleMouse ~= nil then pane:setHandleMouse(true) end
	-- The C mouse senders (lui_cod_events.cpp) put the point in designX / designY -- the space
	-- getRect answers in -- and the button in button ("left" / "right"). x / y are root units and
	-- must not be mixed with getRect. The shipped LUI layer derives leftmousedown / rightmousedown
	-- from mousedown, so both names start a drag; mousemove is the raw event and the one that moves.
	local drag = nil
	local c = controller or 0
	local function point(event)
		if event == nil or event.designX == nil or event.designY == nil then return nil end
		return event.designX, event.designY
	end
	local function startDrag(element, event)
		local x, y = point(event)
		if x == nil then return end
		local left, top, right, bottom = element:getRect()
		if left == nil or top == nil or x < left or x > right or y < top or y > bottom then return end
		drag = {rotate = (event.button == "right" or event.name == "rightmousedown"),
			x = x, y = y, w = right - left, h = bottom - top}
		return true
	end
	pane:registerEventHandler("mousedown", startDrag)
	pane:registerEventHandler("leftmousedown", startDrag)
	pane:registerEventHandler("rightmousedown", startDrag)
	local function stopDrag() drag = nil; return true end
	pane:registerEventHandler("mouseup", stopDrag)
	pane:registerEventHandler("leftmouseup", stopDrag)
	pane:registerEventHandler("leftmouseup_outside", stopDrag)
	pane:registerEventHandler("mousemove", function(element, event)
		if drag == nil then return end
		local x, y = point(event)
		if x == nil then return end
		local dx, dy = x - drag.x, y - drag.y
		drag.x, drag.y = x, y
		if drag.rotate then
			if dx ~= 0 then Engine.ExecNow(c, string.format("emblemRotate %.6f", dx * 0.02)) end
		elseif (dx ~= 0 or dy ~= 0) and drag.w > 0 and drag.h > 0 then
			Engine.ExecNow(c, string.format("emblemMove %.6f %.6f", dx / drag.w, dy / drag.h))
		end
	end)
	log("EMBLEM: painel do editor aceita arrastar (esquerdo move, direito gira)")
end

-- NOT RETAIL (2026-12-06): Undo/Redo do editor. As teclas Z e Y nao estao em uso na tela
-- (A/D/F/R/T/O, Enter e Esc), entao elas viram dois prompts de KBM que mandam emblemUndo e
-- emblemRedo. O C guarda um retrato das 32 camadas antes de cada mudanca; um arrasto inteiro
-- vira um passo so. Os prompts entram depois dos stock porque o InputSourceChanged stock limpa
-- a lista inteira antes de montar a de KBM, entao a montagem e' refeita depois dele.
IX.installEmblemEditorUndo = function(controller)
	local screen = CoD.EmblemEditor
	if screen == nil or screen.uncUndoInstalled then return end
	screen.uncUndoInstalled = true
	screen.uncEnsureUndoPrompts = function(menu)
		if menu == nil or menu.uncUndoPrompt ~= nil then return end
		menu.uncUndoPrompt = CoD.ButtonPrompt.new("", "Undo", menu, "button_prompt_undo", false, false, false, false, "Z")
		menu.uncRedoPrompt = CoD.ButtonPrompt.new("", "Redo", menu, "button_prompt_redo", false, false, false, false, "Y")
	end
	screen.uncUndo = function(menu, event)
		Engine.ExecNow((event and event.controller) or controller or 0, "emblemUndo")
	end
	screen.uncRedo = function(menu, event)
		Engine.ExecNow((event and event.controller) or controller or 0, "emblemRedo")
	end
	local function addUndoPrompts(menu)
		if menu == nil or type(menu.addButtonPrompt) ~= "function" then return end
		if menu.uncUndoPromptAdded or menu.buttonPromptList == nil then return end
		menu.uncUndoPromptAdded = true
		screen.uncEnsureUndoPrompts(menu)
		menu:addButtonPrompt(menu.uncUndoPrompt)
		menu:addButtonPrompt(menu.uncRedoPrompt)
	end
	-- O menu registra o InputSourceChanged stock no momento em que e' criado, quando este wrapper
	-- ainda nao existe; o gancho abaixo nunca era chamado e os prompts de Z/Y nunca entravam no bar
	-- (sem referencia visual e sem tecla). O AddEmblemEditorButtons e' procurado na tabela na hora da
	-- chamada, entao envolve-lo aqui pega o menu ja' criado: ele monta a barra do EDIT LAYER e termina
	-- em RefreshPromptInputSource, entao os dois prompts entram depois da lista pronta.
	local stockAddButtons = screen.AddEmblemEditorButtons
	if type(stockAddButtons) == "function" and not screen.uncAddButtonsWrapped then
		screen.uncAddButtonsWrapped = true
		screen.AddEmblemEditorButtons = function(menu, ...)
			local result = stockAddButtons(menu, ...)
			if menu ~= nil then menu.uncUndoPromptAdded = nil end
			addUndoPrompts(menu)
			return result
		end
	end
	local stockInputSourceChanged = screen.InputSourceChanged
	screen.InputSourceChanged = function(menu, event)
		if stockInputSourceChanged ~= nil then stockInputSourceChanged(menu, event) end
		if event ~= nil and event.source ~= 0 then addUndoPrompts(menu) end
	end
	log("EMBLEM: undo/redo no editor (Z desfaz, Y refaz)")
end

IX.installEmblemEditor = function(menu, controller)
	IX.installEmblemEditorSaveExit(controller)
	IX.installEmblemEditorUndo(controller)
	IX.installEmblemEditorPaneMouse(menu, controller)
	if menu ~= nil and CoD.EmblemEditor ~= nil and type(menu.registerEventHandler) == "function" then
		menu:registerEventHandler("button_prompt_undo", CoD.EmblemEditor.uncUndo)
		menu:registerEventHandler("button_prompt_redo", CoD.EmblemEditor.uncRedo)
	end
end

local createEmblemEditor = LUI.createMenu.EmblemEditor
if createEmblemEditor ~= nil then
	LUI.createMenu.EmblemEditor = function(controller)
		local menu = createEmblemEditor(controller)
		if menu ~= nil and type(menu.setPreviousMenu) == "function" then
			menu:setPreviousMenu("Barracks")
		end
		if menu ~= nil then IX.installEmblemEditor(menu, controller) end
		return menu
	end
end
