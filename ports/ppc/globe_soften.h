/* Expand retail's single texel dots into small soft regional dots. Preserve
 * its computed brightness; the stock globe shader still applies the color. */
static void globe_soften(unsigned char*p,const unsigned char*cells){
 static const unsigned char rx[18]={69,23,14,10,8,7,7,6,6,6,6,7,7,8,10,14,23,69};
 unsigned char brightness[648];
 for(int i=0;i<648;++i){int x=((i%36)*10+5)*1024/360,y=1023-((i/36)*10+5)*1024/180;brightness[i]=cells[i]?p[(y*1024+x)*4]:0;}
 for(unsigned i=0;i<4194304;++i)p[i]=0;
 for(int i=0;i<648;++i)if(brightness[i]){
  int x=((i%36)*10+5)*1024/360,y=1023-((i/36)*10+5)*1024/180,r=rx[i/36];
  for(int dy=-11;dy<=11;++dy){int yy=y+dy;if(yy<0||yy>=1024)continue;
   for(int dx=-r;dx<=r;++dx){int d=dx*dx*1024/(r*r)+dy*dy*1024/121;if(d>=1024)continue;
    unsigned v=(unsigned)brightness[i]*(1024-d)*(1024-d)/1048576;
    unsigned at=(unsigned)(yy*1024+((x+dx+1024)%1024))*4;
    if(v>p[at])p[at]=p[at+1]=p[at+2]=p[at+3]=(unsigned char)v;
   }
  }
 }
}
