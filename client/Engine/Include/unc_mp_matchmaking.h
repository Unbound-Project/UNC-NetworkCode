#pragma once

constexpr char UNC_MP_MATCHMAKING_INFO_KEY[] = "uncMM";

/* NOT RETAIL (2026-12-06): the other half of the policy. A game state that is NOT UNC
   matchmaking says so, so a client keeps the stock team controls (CHANGE TEAM) in a custom or
   server-browser match even when another part of the host still advertises uncMM. */
constexpr char UNC_MP_CUSTOM_INFO_KEY[] = "uncCustom";

bool SV_IsUNCMPMatchmaking();
bool SV_IsUNCMPMatchmakingUI();

// AUTOBALANCE-20261216: scr_teambalance 1 on a matchmaking MP host and in Zombies Grief (g_scr_main.cpp).
void SV_UNCEnableMPAutoBalance();
void SV_UNCAutoBalanceTick(int levelTime);
