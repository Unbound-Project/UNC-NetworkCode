#include <cassert>
#include <cstdio>
#include <cstring>
#include "../../../Game/Client/Executable/modules/cl_party_pc/unc_vote_choices.h"
int main() {
    using namespace UncVoteChoices;
    unsigned char wire[Size]; int p=-1,n=-1;
    const char *revision="1234567890abcdef";
    const unsigned char fixture[Size]={'U','C','V','1','0','1','2','3','4','5','6','7','8','9','a','b','c','d','e','f',1,2,127,4};
    assert(Encode(wire,"0123456789abcdef",513,1151,1152));
    assert(!memcmp(wire,fixture,Size)); // shared Wii U fixture
    assert(Encode(wire,revision,255,1151,1152));
    assert(wire[20]==255 && wire[21]==0 && wire[22]==127 && wire[23]==4);
    assert(Decode(wire,Size,revision,1152,p,n)==1 && p==255 && n==1151);
    for (int size=1;size<Size;++size) assert(Decode(wire,size,revision,1152,p,n)==-1);
    assert(Decode(wire,Size+1,revision,1152,p,n)==-1);
    assert(Decode(wire,Size,"abcdef1234567890",1152,p,n)==-1);
    assert(Decode(wire,Size,revision,255,p,n)==-1);
    assert(Decode(0,0,revision,1152,p,n)==0);
    assert(!Encode(wire,revision,2048,0,2048));
    assert(!Encode(wire,revision,-1,0,2048));
    assert(!Encode(wire,"short",0,0,2048));
    assert(Encode(wire,"",0,0,1));
    assert(!memcmp(wire+4,"0000000000000000",16));
    assert(Decode(wire,Size,"",1,p,n)==1 && p==0 && n==0);
    wire[0]='X'; assert(Decode(wire,Size,"",1,p,n)==-1);
    // Exhaust every host installation subset of eight maps, preserving original
    // indexes across mode pools, sparse sets, wraparound and single-map hosts.
    for (int mask=0;mask<256;++mask) for (int modes=1;modes<=32;++modes) {
        bool installed[8]; for (int i=0;i<8;++i) installed[i]=(mask&(1<<i))!=0;
        for (int entry=0;entry<8*modes;++entry) for (int legacy=0;legacy<2;++legacy) {
            int next=NextInstalled(entry,8,modes,installed,legacy!=0);
            if (!mask) { assert(next==-1); continue; }
            assert(next>=0 && next<8*modes && installed[next/modes]);
            int expectedMap=entry/modes;
            do { expectedMap=(expectedMap+1)%8; } while (!installed[expectedMap]);
            assert(next/modes==expectedMap);
            assert(next%modes==(legacy ? expectedMap%modes : (entry%modes+1)%modes));
            assert(Encode(wire,revision,entry,next,8*modes));
            assert(Decode(wire,Size,revision,8*modes,p,n)==1 && p==entry && n==next);
        }
    }
    assert(Encode(wire,revision,2047,2047,2048));
    assert(Decode(wire,Size,revision,2048,p,n)==1 && p==2047 && n==2047);
    puts("UCV1 roundtrip, malformed/revision/bounds, sparse/full/empty/single-map exhaustive tests passed");
}
