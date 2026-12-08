/* Platform-independent bounded parser. Caller validates sender and socket.
 * Session snapshots are copies of published rows, never pointers to this cache. */
#include "mm_catalog.h"
static int equal(const char*a,const char*b){while(*a&&*a==*b){++a;++b;}return *a==*b;}
static U32 length(const char*s){U32 n=0;while(s[n])++n;return n;}
static void copy(char*d,const char*s){while((*d++=*s++));}
static void zero(void*p,U32 n){U8*b=p;while(n--)*b++=0;}
int mm_id(const char*s){if(!s||*s<'a'||*s>'z'||equal(s,"zm"))return 0;U32 n=0;for(;*s;++s){if(++n>15||!((*s>='a'&&*s<='z')||(*s>='0'&&*s<='9')||*s=='_'))return 0;}return 1;}
int mm_revision(const char*s){if(!s||length(s)!=16)return 0;for(int i=0;i<16;++i)if(!((s[i]>='0'&&s[i]<='9')||(s[i]>='a'&&s[i]<='f')))return 0;return 1;}
int mm_legacy(const char*s){return equal(s,"tdm")||equal(s,"ffa")||equal(s,"objective")||equal(s,"party");}
static void hex8(char*b,U32 x){const char*h="0123456789abcdef";for(int i=0;i<8;++i)b[i]=h[(x>>(28-4*i))&15];b[8]=0;}
void mm_catalog_begin(MMCatalog*c,const char*wanted,U32 now){
 if(*wanted&&!mm_revision(wanted))return;
 copy(c->wanted,wanted);hex8(c->nonce,now);hex8(c->nonce+8,++c->serial);
 c->mask=0;c->pending_count=0;c->pending_version=0;c->pending_revision[0]=0;c->waiting=1;
}
static int number(const char*s){if(!*s||(*s=='0'&&s[1]))return -1;int n=0,i=0;while(*s){if(++i>2||*s<'0'||*s>'9')return -1;n=n*10+*s++-'0';}return n;}
static int csv(const char*s,U32 cap,int limit,int maps){
 U32 n=length(s);if(!n||n>=cap)return 0;int count=0;const char*start=s;
 while(*start){const char*end=start;while(*end&&*end!=',')++end;int z=(int)(end-start);if(!z||z>63||++count>limit)return 0;
  if(maps&&(z<4||start[0]!='m'||start[1]!='p'||start[2]!='_'))return 0;
  for(int i=0;i<z;++i){char x=start[i];if(!((x>='a'&&x<='z')||(x>='0'&&x<='9')||x=='_'))return 0;}
  for(const char*p=s;p<start;){const char*q=p;while(*q&&*q!=',')++q;if(q-p==z){int i=0;while(i<z&&p[i]==start[i])++i;if(i==z)return 0;}p=*q?q+1:q;}
  if(!*end)break;start=end+1;if(!*start)return 0;
 }return 1;
}
static const char*icon(const char*id,const char*s){
 const char*allowed[]={"playlist_generic_01","playlist_standard","playlist_party","playlist_tdm","playlist_ffa","playlist_domination","playlist_search_destroy","playlist_ctf","playlist_headquarters","playlist_demolition","playlist_koth","playlist_kill_confirm","playlist_sharpshooter","playlist_sticks_and_stones","playlist_one_chamber","playlist_gungame"};
 if(s&&length(s)<64)for(U32 i=0;i<sizeof(allowed)/sizeof(*allowed);++i)if(equal(s,allowed[i]))return allowed[i];
 return equal(id,"tdm")?"playlist_tdm":equal(id,"objective")?"playlist_domination":equal(id,"party")?"playlist_party":"playlist_generic_01";
}
int mm_catalog_take(MMCatalog*c,const char*packet,U32 size,int trusted,U32 now){
 if(!trusted||!c->waiting||size<10||size>1600)return 0;
 char b[1601];for(U32 i=0;i<size;++i){unsigned char v=(unsigned char)packet[i];if(!v||v>126||v<10||(v>10&&v<32))return 0;b[i]=(char)v;}b[size]=0;
 char*body=b;while(*body&&*body!='\n')++body;if(!*body)return 0;*body++=0;
 char*w[6];int n=0;char*p=b;while(*p){if(n==6||*p==' ')return 0;w[n++]=p;while(*p&&*p!=' ')++p;if(*p)*p++=0;}
 if(n<5||!equal(w[0],"T6IX1"))return 0;int v2=equal(w[1],"playlist2");
 if((!v2&&!equal(w[1],"playlist"))||n!=(v2?6:5)||!equal(w[2],c->nonce)||!mm_revision(w[3])||(*c->wanted&&!equal(c->wanted,w[3])))return 0;
 int index=number(w[4]),count=v2?number(w[5]):4;if(count<1||count>32||index<0||index>=count)return 0;
 char*f[5]={body,0,0,0,0};for(int i=1;i<4;++i){p=f[i-1];while(*p&&*p!='\n')++p;if(!*p)return 0;*p++=0;f[i]=p;}
 p=f[3];while(*p&&*p!='\n')++p;if(*p){if(!v2)return 0;*p++=0;f[4]=p;while(*p){if(*p=='\n')return 0;++p;}}
 const char*legacy[]={"tdm","ffa","objective","party"};
 if(!mm_id(f[0])||(!v2&&!equal(f[0],legacy[index]))||!length(f[1])||length(f[1])>=64||!csv(f[2],256,24,0)||!csv(f[3],1024,48,1))return 0;
 for(p=f[1];*p;++p)if(*p<32||*p>126)return 0;
 if(!equal(w[3],c->pending_revision)){c->mask=0;copy(c->pending_revision,w[3]);c->pending_count=count;c->pending_version=v2?2:1;}
 else if(c->pending_count!=count||c->pending_version!=(v2?2:1))return 0;
 MMPlaylist row;zero(&row,sizeof(row));copy(row.id,f[0]);copy(row.name,f[1]);copy(row.modes,f[2]);copy(row.maps,f[3]);copy(row.icon,icon(row.id,f[4]));
 for(int i=0;i<count;++i)if((c->mask&(1u<<i))&&i!=index&&equal(c->pending[i].id,row.id))return 0;
 if(c->mask&(1u<<index)){const U8*a=(const U8*)&row,*z=(const U8*)&c->pending[index];for(U32 i=0;i<sizeof(row);++i)if(a[i]!=z[i])return 0;}
 c->pending[index]=row;c->mask|=1u<<index;
 if(c->mask==(count==32?~0u:(1u<<count)-1)){for(int i=0;i<count;++i)c->rows[i]=c->pending[i];c->count=count;copy(c->revision,w[3]);c->received=now;c->waiting=0;return 2;}
 return 1;
}
/* PC's built-in roster (cl_party_frame.cpp s_uncFallbackMaps/Objectives/PartyModes and names, 320-326, 496-513).
   A PC host advertises a legacy playlist without mmrev only while it runs this roster, and its vote indices (UCV1)
   count into it, so a client of that host must use it too. Keep it identical to PC's. */
int mm_fallback(MMPlaylist*p,const char*id){
 const int objective=equal(id,"objective"),party=equal(id,"party"),ffa=equal(id,"ffa");
 if(!objective&&!party&&!ffa&&!equal(id,"tdm"))return 0;
 zero(p,sizeof(*p));copy(p->id,id);
 copy(p->name,objective?"OBJECTIVE BASED":party?"PARTY MODES":ffa?"FREE-FOR-ALL":"TEAM DEATHMATCH");
 copy(p->modes,objective?"dom,hq,koth,sd,dem,ctf,conf":party?"gun,shrp,oic,sas":ffa?"dm":"tdm");
 copy(p->maps,"mp_raid,mp_slums,mp_hijacked,mp_express,mp_carrier,mp_drone,mp_meltdown,mp_overflow,mp_nightclub,mp_la,mp_socotra,mp_turbine,mp_village,mp_dockside");
 copy(p->icon,icon(id,0));return 1;
}
const MMPlaylist*mm_catalog_find(const MMCatalog*c,const char*id,const char*rev){if(*rev&&!equal(rev,c->revision))return 0;for(int i=0;i<c->count;++i)if(equal(c->rows[i].id,id))return c->rows+i;return 0;}
/* 0 absent legacy metadata, 1 authoritative (including explicit empty), -1 invalid. */
int mm_join_metadata(const char*s,char*id,char*rev){
 id[0]=rev[0]=0;if(*s!='\\')return 0;int have_id=0,have_rev=0;
 while(*s){if(*s++!='\\')return -1;const char*k=s;while(*s&&*s!='\\')++s;U32 kn=(U32)(s-k);if(!*s)return -1;++s;const char*v=s;while(*s&&*s!='\\')++s;U32 vn=(U32)(s-v);char*out=0;
  if(kn==2&&k[0]=='m'&&k[1]=='m'){if(have_id++||vn>=16)return -1;out=id;}
  else if(kn==5&&k[0]=='m'&&k[1]=='m'&&k[2]=='r'&&k[3]=='e'&&k[4]=='v'){if(have_rev++||vn>=17)return -1;out=rev;}
  if(out){for(U32 i=0;i<vn;++i)out[i]=v[i];out[vn]=0;}
 }
 if(!have_id)return have_rev?-1:0;
 if((*id&&!equal(id,"zm")&&!mm_id(id))||(*rev&&!mm_revision(rev))||(!*id&&*rev)||(*id&&!equal(id,"zm")&&!*rev&&!mm_legacy(id)))return -1;
 return 1;
}
