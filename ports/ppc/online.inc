/* Same UNC network-wide count endpoint as the PC client. It is not the sum
 * of this client's filtered server rows. Sender validation occurs in unc_frame. */
static U32 online_sent,online_received,online_tries;
static int online_waiting,online_sent_once,online_valid;
static void online_reset(void){
 online_sent=online_received=online_tries=0;online_waiting=online_sent_once=online_valid=0;
 Dvar_SetFromStringByName("ub_unc_online_players","");Dvar_SetFromStringByName("ub_unc_online_lobbies","");
 Dvar_SetFromStringByName("ub_unc_online_status","waiting");
}
static void online_send(void){
 char b[48];char*p=text(b,"T6IX1 count ");text(p,*cookie?cookie:"-");
 pc_index_send(ix_ip,ix_port,b,(int)len(b));online_sent=Sys_Milliseconds();online_sent_once=online_waiting=1;++online_tries;
}
static void online_tick(void){
 U32 now=Sys_Milliseconds();
 if(ix_ip&&(!online_sent_once||now-online_sent>=(online_waiting&&online_tries<3?3000u:15000u)))online_send();
 Dvar_SetFromStringByName("ub_unc_online_status",online_valid?(now-online_received>45000?"cached":"live"):"waiting");
}
static void online_take(char**w,int n){
 U32 players,lobbies;
 if(!online_waiting||n!=4||!heat_uint(w[2],&players)||!heat_uint(w[3],&lobbies)||players>1000000||lobbies>1000000)return;
 online_received=Sys_Milliseconds();online_valid=1;online_waiting=0;online_tries=0;
 setnum("ub_unc_online_players",players);setnum("ub_unc_online_lobbies",lobbies);
 Dvar_SetFromStringByName("ub_unc_online_status","live");
}
