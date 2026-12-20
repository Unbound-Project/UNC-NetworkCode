.text
/* F120, the one site of unc_award.c that needs to leave the game's routine early.

   0x0230d3fc in GScr_AddRankXP, "bl GScr_AddRankXPToPlayerEnt": r3 the entity, r4 the client, r5 the value. The word
   carries no relocation. r23 is score info, r22 the argument count, r27 the item and sp+24 the unscaled
   score integer. unc_award_event makes the awards (through unc_add_rank_xp, which is the game's routine
   unless this console hosts a UNC matchmaking match) and says whether the match is such a one. If it is, GScr_AddRankXP
   ends here, at its own exit (award_script_exit, 0x0230d7fc: it restores its saved registers from its frame and loads
   its link register from there), as the Windows build's does: the medal, player-stat and weapon-XP parts that follow
   write the host's copy of a player's online stats, which a System Link player does not have. Otherwise back to the
   instruction after the call. */
.global unc_award_site
unc_award_site:
    mr 6,23
    mr 7,22
    mr 8,27
    lwz 9,24(1)
    mflr 0
    stwu 1,-16(1)
    stw 0,20(1)
    bl unc_award_event
    lwz 0,20(1)
    addi 1,1,16
    mtlr 0
    cmpwi 3,0
    beqlr
    b award_script_exit

/* F122, the two Zombies stat sites of unc_award.c: each replaces "bl LiveStats_ShouldSetStats" and carries no relocation.
   0x0230dbd0 in GScr_AddPlayerStat: r30 is the player's entity; this routine always sets the global stat.
   0x0230dd00 in GScr_AddPlayerStatWithGameType: r29 is the entity, r31 whether the global stat is set too. */
.global unc_zm_gate_a
unc_zm_gate_a:
    mr 3,30
    li 4,1
    b unc_zm_stat_gate
.global unc_zm_gate_b
unc_zm_gate_b:
    mr 3,29
    mr 4,31
    b unc_stat_gate_b
/* F125, 0x02308e0c in GScr_SetDStat: r29 is the player's entity */
.global unc_dstat_shim
unc_dstat_shim:
    mr 3,29
    b unc_dstat_gate

/* F146, the stock match report's own row (unc_award.c, unc_aar_self). 0x028d6f58 in Engine.GetAARScoreboard's Lua call,
   "bl Live_GetXuid": r3 is the controller; the routine keeps the local client in r22, the row's place by score in r28 and
   the row's player id in r16 (high word) and r17. The word carries no relocation. The answer comes back in r3 and r4 as
   Live_GetXuid's does, to the instruction after the call. */
.global unc_aar_self_site
unc_aar_self_site:
    mr 4,22
    mr 5,28
    mr 6,16
    mr 7,17
    b unc_aar_self
