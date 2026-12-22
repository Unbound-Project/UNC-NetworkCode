#ifndef T6_NX
// NOT RETAIL (diagnostic, 2026-12-02): where the emblem set should come from. The loader never ran
// for the zones this client loads (no "[emblem] Load_EmblemSetPtr" line in the log), so ask the DB
// for the asset by name. DB_FindXAssetEntry is the safe lookup: DB_FindXAssetHeader would try to
// create a default entry and Com_Error(ERR_DROP) because the only default candidate is this same
// missing name. Runs on the main thread, once per Barracks open, after common_mp is in.
static void EmblemSet_DiagLookup(void)
{
    XAssetEntry *entry = DB_FindXAssetEntry(ASSET_TYPE_EMBLEMSET, (char *)"emblemset");
    if (entry == (XAssetEntry *)0) {
        Com_Printf(0, "[emblem] db: nenhum asset 'emblemset' nas zonas carregadas (s_emblemSet %s)\n",
                   s_emblemSet != (EmblemSet *)0 ? "set" : "NULL");
        // NOT RETAIL (2026-12-02): the asset is not in these game files (OpenAssetTools lists every
        // MP fastfile with no EMBLEM_SET), so the CALLING CARDS screen would stay empty forever.
        // Publish the set rebuilt from mp/emblemsOrBackings.csv instead
        // (lui_cod_mp_seam_client.cpp).
        LUI_CoD_MPSeam_EmblemCatalogSet();
        return;
    }
    {
        EmblemSet *set = (EmblemSet *)entry->asset.header.emblemSet;
        Com_Printf(0, "[emblem] db: 'emblemset' zona %d, icons %d, backgrounds %d, s_emblemSet %s\n",
                   (int)entry->zoneIndex,
                   set != (EmblemSet *)0 ? set->iconCount : -1,
                   set != (EmblemSet *)0 ? set->backgroundCount : -1,
                   s_emblemSet != (EmblemSet *)0 ? "set" : "NULL");
        if (s_emblemSet == (EmblemSet *)0 && set != (EmblemSet *)0) {
            s_emblemSet = set;
            Com_Printf(0, "[emblem] s_emblemSet <- asset 'emblemset' (icons %d backgrounds %d)\n",
                       set->iconCount, set->backgroundCount);
        }
    }
}
#endif
