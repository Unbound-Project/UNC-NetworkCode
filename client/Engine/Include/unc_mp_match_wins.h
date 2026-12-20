#pragma once

constexpr int UNC_COMBAT_TRAINING_WIN = 32;
bool SV_UsesUNCMPProgression();
bool SV_ForwardUNCMPWin(unsigned clientNum, bool combatTraining);
// WEAPONLEVELS-20261216: weapon XP for a player's weapon (stats table item), as "T uncgunxp <item> <xp>".
void SV_SendUNCGunXP(unsigned clientNum, int item, int xp);
// CAMOCHALLENGES-20261216: a weapon stat the scripts counted (addweaponstat), summed per player and sent as
// "T uncwstat <item> <attachments> <flags> <value> <stat> ..." by SV_FlushUNCWeaponStats (once per frame).
enum : unsigned {
  UNC_WSTAT_NO_ATTACHMENT_STATS = 1u,   // retail's "noAtt"/"noPerk" special stats apply (not a 0x10 session)
  UNC_WSTAT_NO_PERKS = 2u,              // the player has no perk: the "noPerk" stat
  UNC_WSTAT_ALT_SELECTFIRE = 4u,        // select fire in its alt mode: the select fire attachment stat
  UNC_WSTAT_CHALLENGES = 8u,            // GScr_ChallengesEnabled on the host
};
void SV_QueueUNCWeaponStat(unsigned clientNum, int item, unsigned attachments, unsigned flags, int value,
                           const char *stat);
void SV_FlushUNCWeaponStats(int levelTime);
