/* Browser-only bounded probes; no join, qport or presence changes. */
static U32 ping_generation,ping_cursor,ping_next;
static int ping_running;
static void ping_reset(void){++ping_generation;if(!ping_generation)++ping_generation;ping_cursor=0;ping_running=0;}
static char*ping_token(char*p,U32 i){p=decimal(p,ping_generation);p=text(p,":");return decimal(p,i);}
static int ping_parse(const char*s,U32*g,U32*i){
 char a[11],b[11];U32 n=0;while(*s&&*s!=':'){if(n==10)return 0;a[n++]=*s++;}a[n]=0;if(*s++!=':')return 0;
 n=0;while(*s){if(n==10)return 0;b[n++]=*s++;}b[n]=0;
 return heat_uint(a,g)&&heat_uint(b,i);
}
static void ping_begin(void){ping_reset();ping_running=1;ping_next=Sys_Milliseconds();for(U32 i=0;i<count;++i){rows[i].ping=-1;rows[i].ping_stage=0;rows[i].ping_route=0;}}
static void ping_tick(void){
 if(!ping_running||active||operation||resolving||!hex_ok(cookie))return;
 U32 now=Sys_Milliseconds(),pending=0;
 for(U32 i=0;i<count;++i)if(rows[i].ping_stage==1||rows[i].ping_stage==2){if(now-rows[i].probe_at>4000)rows[i].ping_stage=4;else ++pending;}
 if(ping_cursor>=count){if(!pending)ping_running=0;return;}
 if(pending>=4||(int)(now-ping_next)<0)return;
 U32 i=ping_cursor++;Row*r=rows+i;char b[128];char*p=text(b,r->ip?"T6IX1 ping ":"T6IX1 probe ");
 if(!r->ip){p=text(p,cookie);p=text(p," ");}p=ping_token(p,i);
 if(!r->ip){p=text(p," ");text(p,r->id);}
 r->probe_at=r->route_at=now;r->ping_stage=1;ping_next=now+200;
 pc_index_send(r->ip?r->ip:ix_ip,r->ip?r->port:ix_port,b,(int)len(b));
}
static void ping_take(U32 ip,unsigned short port,char**w,int n){
 int broker=ip==ix_ip&&port==ix_port;U32 generation,i;
 if(!ping_running||active||operation||n<3||!ping_parse(w[2],&generation,&i)||generation!=ping_generation||i>=count)return;
 Row*r=rows+i;U32 now=Sys_Milliseconds();if(now-r->probe_at>4000)return;
 if(!broker){if(n==3&&eq(w[1],"pong")&&r->ip==ip&&r->port==port&&r->ping_stage==1){r->ping=(int)(now-r->route_at);r->ping_stage=3;++revision;}return;}
 if(n!=4||r->ip||!eq(w[3],r->id))return;
 if(eq(w[1],"probeready")&&r->ping_stage==1){
  char b[128];char*p=text(b,"T6IX1 routeping ");p=text(p,cookie);p=text(p," ");p=ping_token(p,i);p=text(p," ");text(p,r->id);
  r->ping_stage=2;r->route_at=now;pc_index_send(ix_ip,ix_port,b,(int)len(b));
 }else if(eq(w[1],"routepong")&&r->ping_stage==2){r->ping=(int)(now-r->route_at);r->ping_route=1;r->ping_stage=3;++revision;}
}
