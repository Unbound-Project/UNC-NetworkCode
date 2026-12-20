/* Main-thread UNC quick rows; never cache a transport address or a PIN. */
typedef struct {Row row;U32 zombie;} Recent;
static Recent recent[3];
static void remember(const Row*r){
 U32 at=0;while(at<3&&(!eq(recent[at].row.id,r->id)||recent[at].zombie!=(session_modes&16)))++at;
 if(at>2)at=2;for(U32 i=at;i>0;--i)recent[i]=recent[i-1];
 recent[0].row=*r;recent[0].zombie=session_modes&16;
}
static void quick_row(const char*kind,U32 slot,const Row*r,int index){
 char key[40],b[384];char*p=text(key,"ub_unc_");p=text(p,kind);decimal(p,slot);b[0]=0;
 if(r&&*r->id){p=text(b,r->id);p=text(p,"|");if(index<0)p=text(p,"-");else p=decimal(p,(U32)index);
  p=text(p,"|");p=decimal(p,epoch);p=text(p,"|");p=text(p,r->name);p=text(p,"|");p=text(p,r->map);
  p=text(p,"|");p=text(p,r->mode);p=text(p,"|");p=decimal(p,r->players);p=text(p,"|");p=decimal(p,r->max);
  p=text(p,"|");p=decimal(p,r->lock);p=text(p,"|");p=text(p,r->state);p=text(p,"|");p=text(p,r->plat);p=text(p,"|");p=text(p,r->mod);p=text(p,"|");if(index<0||r->ping<0)text(p,"-1");else decimal(p,(U32)r->ping);
 }Dvar_SetFromStringByName(key,b);
}
static void quick_publish(void){
 int best[4]={-1,-1,-1,-1};
 for(U32 i=0;i<count;++i){
  if(rows[i].lock||(rows[i].max&&rows[i].players>=rows[i].max))continue;
  for(int j=0;j<4;++j)if(best[j]<0||rows[i].players>rows[best[j]].players){
   for(int k=3;k>j;--k)best[k]=best[k-1];best[j]=(int)i;break;
  }
 }
 for(U32 i=0;i<4;++i)quick_row("top",i,best[i]<0?0:&rows[best[i]],best[i]);
 U32 shown=0;
 for(U32 i=0;i<3;++i)if(*recent[i].row.id&&recent[i].zombie==(session_modes&16)){
  int found=-1;for(U32 j=0;j<count;++j)if(eq(rows[j].id,recent[i].row.id)){found=(int)j;break;}
  quick_row("recent",shown++,found<0?&recent[i].row:&rows[found],found);
 }
 while(shown<3)quick_row("recent",shown++,0,-1);
}
