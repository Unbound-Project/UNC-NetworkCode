// Kennel's Wii U CSC uses setdvar for these client-owned visual settings.
// Keep the exception exact-name and k9-only; do not weaken general script policy.
#ifndef KENNEL_ATMOSPHERE_POLICY_H
#define KENNEL_ATMOSPHERE_POLICY_H
static bool Kennel_NameEquals(const char *a, const char *b)
{
    if (!a || !b) return false;
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}
static bool Kennel_IsAtmosphereDvar(const char *mode, const char *name)
{
    if (!mode || !name || !Kennel_NameEquals(mode, "k9")) return false;
    static const char *const names[] = {
        "r_filmUseTweaks", "r_filmTweakEnable", "r_lightTweakSunLight",
        "r_lightTweakSunColor", "r_lightGridEnableTweaks", "r_lightGridIntensity",
        "r_lightGridContrast", "r_skyColorTemp", "r_sky_intensity_factor0",
        "r_sky_intensity_factor1", "r_skyRotation", "cg_useColorControl",
        "cg_colorScale", "cg_colorSaturation", "cg_colorTemp"
    };
    for (unsigned i = 0; i < sizeof(names) / sizeof(names[0]); ++i)
        if (Kennel_NameEquals(name, names[i])) return true;
    return false;
}
static bool Kennel_IsAtmosphereSignal(const char *mode, const char *name)
{
    return mode && name && Kennel_NameEquals(mode, "k9") &&
        (Kennel_NameEquals(name, "ui_surv_atmosphere") ||
         Kennel_NameEquals(name, "ui_surv_atmosphere_gen"));
}
#endif
