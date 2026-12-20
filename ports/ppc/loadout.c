#include "endpoint.h"
extern volatile U32 active,stage;
extern int join_local;
extern void saved_reliable(int,const char*);
extern const char*pc_config_string(int);
extern void Dvar_SetFromStringByName(const char*,const char*),pc_log_write(void);
/* PC Cmd_MenuResponse_f rejects a stale server ID. Preserve the menu index and
   response exactly; configstring 3 is the received host's authoritative ID. */
static int menu_command(const char*s,char*out){
 unsigned len=0;while(s[len]&&len<180)++len;if(len==180)return 0;
 unsigned at=3,start=at;while(s[at]>='0'&&s[at]<='9')++at;
 if(at==start||s[at]!=' ')return 0;unsigned tail=at++;
 start=at;while(s[at]>='0'&&s[at]<='9')++at;
 if(at==start||s[at++]!=' '||!s[at])return 0;
 for(;s[at];++at)if(s[at]<=' '||s[at]=='"'||s[at]==';')return 0;
 const char*id=pc_config_string(3);unsigned n=0,v=0;
 if(!id||!*id)return 0;
 while(id[n]){if(n>=3||id[n]<'0'||id[n]>'9')return 0;v=v*10+id[n++]-'0';}
 if(v>255||3+n+len-tail>=180)return 0;
 out[0]='m';out[1]='r';out[2]=' ';unsigned j=3;
 for(unsigned i=0;i<n;++i)out[j++]=id[i];
 while(s[tail])out[j++]=s[tail++];out[j]=0;return 1;
}
void pc_reliable(int local,const char*s){
 int record=active&&stage==2&&local==join_local&&s&&s[0]=='m'&&s[1]=='r'&&s[2]==' ';
 char text[181],fixed[181];const char*send=s;
 if(record){
  if(menu_command(s,fixed))send=fixed;
  unsigned i=0;for(;send[i]&&i<180;++i)text[i]=send[i];text[i]=0;
  Dvar_SetFromStringByName("ub_class_command",text);
  Dvar_SetFromStringByName("ub_class_status",send==fixed?"queued_host_serverid":"queued_unmodified_unvalidated");
 }
 saved_reliable(local,send);
 if(record)pc_log_write();
}
