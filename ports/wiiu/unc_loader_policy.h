#ifndef UNC_LOADER_POLICY_H
#define UNC_LOADER_POLICY_H

/* The pinned resident CS60 loader implements the CS59 status protocol.
   commit_selection() publishes the active folder and fastfile, then exposes
   loose scripts and custom_scripts through a packed table. STATE becomes
   2 only after COUNT and all records have been written. Unloading clears
   STATE before retiring the old data. A pending selection, a cancelled load
   or the base UI alone must not disqualify a stock match. */
extern volatile unsigned char native_mod_current[128],native_mod_zone[256];
extern volatile unsigned native_mod_pack[2];

static int unc_resident_modified(void){
 if(native_mod_current[0]||native_mod_zone[0])return 1;
 return __atomic_load_n(&native_mod_pack[0],__ATOMIC_ACQUIRE)==2&&native_mod_pack[1]!=0;
}

#endif
