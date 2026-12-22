#pragma once
// Shortcuts are allowlisted. No player-provided text becomes an asset path.
struct UncBadge {
    const char *id, *shortcut, *token, *material;
    float aspect;
};
#define UNC_BADGE(code, key, asset, ratio) {code, "unc_" key, "^Bunc_" key "^", "menu_unc_" asset, ratio}
static const UncBadge uncBadges[] = {
    UNC_BADGE("PS3","ps3","ps3",91.f/74),
    UNC_BADGE("XBOX","xbox","xbox",1.f),
    UNC_BADGE("WIIU","wiiu","wiiu",78.f/60),
    UNC_BADGE("APK","apk","apk",68.f/78),
    UNC_BADGE("IOS","ios","ios",65.f/78),
    UNC_BADGE("PC","pc","pc",1.f),
    UNC_BADGE("MAC","macos","macos",78.f/72),
    UNC_BADGE("LIN","linux","linux",66.f/78),
    UNC_BADGE("VITA","vita","vita",2.f),
    UNC_BADGE("LHH","linux_handheld","linux_handheld",100.f/54),
    UNC_BADGE("NX","nx","nx",1.f),
    UNC_BADGE("NX2","nx2","nx",1.f),
    UNC_BADGE("X360","x360","xbox",1.f),
    UNC_BADGE("android","android","apk",68.f/78),
    UNC_BADGE("switch","switch","nx",1.f),
    UNC_BADGE("macos","mac","macos",78.f/72),
    UNC_BADGE("linux","lin","linux",66.f/78),
    UNC_BADGE("linux_handheld","lhh","linux_handheld",100.f/54)
};
#undef UNC_BADGE
static const UncBadge *UncFindBadge(const char *s, bool shortcut)
{
    if (!s || !*s || (shortcut && *s != 'u' && *s != 'U')) return 0;
    for (unsigned i=0;i<sizeof(uncBadges)/sizeof(uncBadges[0]);++i) {
        const UncBadge *b = &uncBadges[i];
        const char *a = shortcut ? b->shortcut : b->id;
        const char *p = s;
        while (*p && *a && (*p == *a || ((*p|32)==(*a|32) && (*a|32)>='a' && (*a|32)<='z'))) { ++p; ++a; }
        if (!*p && !*a) return b;
    }
    return 0;
}
