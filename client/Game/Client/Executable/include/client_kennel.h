#pragma once
// Native optional MP mode: no fs_game/mod-folder search paths.
extern "C" bool Content_KennelIsZone(const char *name);
extern "C" bool Content_KennelReady(void);
extern "C" void Content_KennelRegisterGametype(void);
extern "C" void Content_KennelPending(const char *gametype);
extern "C" void Content_KennelLeaveLevel(void);
extern "C" void Content_KennelFrontend(void);
extern "C" bool Content_KennelPrepareZones(XZoneInfo *out, uint capacity, uint *count);
extern "C" void Content_KennelValidate(void);
