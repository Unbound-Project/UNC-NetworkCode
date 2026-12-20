/* Independent model of native MSG_ReadByte/MSG_ReadData, audited at
 * 0x0243b760/0x0243c494. Null split access is recorded instead of crashing the
 * test process. Fields are transferred explicitly, so host pointer width does
 * not accidentally redefine the Wii U's 32-bit msg_t layout. */
typedef struct {const U8 *data,*split;int size,split_size,readcount,bit,overflow,null_access;} CafeReader;
static CafeReader cafe_reader(const HostMsg*m){
 CafeReader r={0};r.data=*(U8*const*)(m->bytes+8);r.size=*(const U32*)(m->bytes+0x14);
 r.split_size=*(const U32*)(m->bytes+0x18);r.readcount=*(const U32*)(m->bytes+0x1c);
 r.bit=*(const U32*)(m->bytes+0x20);return r;
}
static int cafe_byte(CafeReader*r){
 if(r->readcount>=r->size+r->split_size){r->overflow=1;return -1;}
 if(r->readcount>=r->size){if(!r->split){r->null_access=1;return -2;}return r->split[r->readcount++-r->size];}
 return r->data[r->readcount++];
}
static void cafe_data(CafeReader*r,U8*out,int n){
 int end=r->readcount+n;
 if(end>r->size+r->split_size){r->overflow=1;memset(out,255,n);return;}
 int remaining=n,at=r->readcount;
 if(at<r->size){int take=r->size-at;if(take>remaining)take=remaining;memcpy(out,r->data+at,take);out+=take;at+=take;remaining-=take;}
 if(remaining){if(!r->split){r->null_access=1;return;}memcpy(out,r->split+at-r->size,remaining);}
 r->readcount=end;
}
static void test_cafe_reader_regression(void){
 U8 body[16]={'v',0,0,0,0,0,2,1,8,0,0,0,20,0x11,0x22,0x33},out[20];
 CafeReader old={body,0,16,2,16,0,0,0};
 assert(cafe_byte(&old)==-2&&old.null_access); /* F36 fields reproduce null read. */
 old=(CafeReader){body,0,16,2,16,0,0,0};cafe_data(&old,out,1);assert(old.null_access);
 CafeReader fixed={body,0,16,0,2,0,0,0};
 assert(cafe_byte(&fixed)==0);cafe_data(&fixed,out,4);assert(out[3]==2);
 assert(cafe_byte(&fixed)==1);int len=cafe_byte(&fixed);assert(len==8);
 cafe_data(&fixed,out,len-1);assert(out[3]==20&&out[6]==0x33&&fixed.readcount==16&&!fixed.overflow&&!fixed.null_access);
 assert(cafe_byte(&fixed)==-1&&fixed.overflow&&!fixed.null_access);
 fixed=(CafeReader){body,0,16,0,15,0,0,0};cafe_data(&fixed,out,2);
 assert(fixed.overflow&&!fixed.null_access&&out[0]==255&&out[1]==255&&fixed.readcount==15);
 /* Valid native split behavior confirms the model does not simply disable it. */
 U8 split[]={0xaa,0xbb};fixed=(CafeReader){body,split,16,2,15,0,0,0};cafe_data(&fixed,out,3);
 assert(!fixed.overflow&&!fixed.null_access&&fixed.readcount==18&&out[0]==0x33&&out[1]==0xaa&&out[2]==0xbb);
 puts("PASS: real Cafe msg_t fields reproduce F36 null split read; fixed primary cursor, exact end, truncation and valid split-buffer semantics");
}
