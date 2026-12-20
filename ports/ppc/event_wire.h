/* Native name table 0x10159d78 versus current PC entity_event_t.
 * Cafe inserts EV_THROWBACK at 50; PC alone has PROJECTILE_PASS_THROUGH
 * at 239. Unsupported presentation events become EV_NONE, never a different
 * event with an incompatible parameter. Gameplay remains server-authoritative.
 */
static unsigned event_from_pc(unsigned v){return v<50?v:v<239?v+1:0;}
static unsigned event_to_pc(unsigned v){return v<50?v:v==50?0:v<240?v-1:0;}
static unsigned event_type_from_pc(unsigned v){return v<=21?v:21+event_from_pc(v-21);}
static unsigned event_type_to_pc(unsigned v){return v<=21?v:21+event_to_pc(v-21);}
