// BO2_NOT_RETAIL: the single switch for code in this client that retail
// t6mp.exe does not have.
//
// Project rule: every statement, function or file section that is not a
// transcription of retail sits inside
//
//     #if BO2_NOT_RETAIL // NOT RETAIL: <one-line reason>
//     ...
//     #endif
//
// so it can be found with one grep and removed with one edit. A comment alone
// is not enough. With BO2_NOT_RETAIL set to 0 the client must still compile and
// behave as retail does (for example: no injected CREATE GAME button, no
// diagnostic prints, retail's unchecked dereferences).
//
// Not covered by the switch: omissions. Leaving out an anti-tamper probe or a
// Demonware pump adds no code; those stay documented in the banner comments.
//
// Game/Client/Executable/modules/hks_pc/hks_types.h repeats the #ifndef default because the
// headless LUI self-test compiles lui_pc / hks_pc without this include path.
#pragma once

#ifndef BO2_NOT_RETAIL
#define BO2_NOT_RETAIL 1
#endif
