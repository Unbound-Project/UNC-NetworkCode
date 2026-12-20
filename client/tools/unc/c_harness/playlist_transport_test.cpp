// Runs the shipped indexer client parser/state machine with a deterministic
// clock and captured sends. No sockets, game process or public server required.
#define _CRT_SECURE_NO_WARNINGS
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
static DWORD testNow = 1000;
static DWORD TestTickCount(void) { return testNow; }
static std::vector<std::string> sent;
#define GetTickCount TestTickCount
#include "../../../Game/Client/Executable/modules/net_direct_pc/net_direct_index.cpp"
#undef GetTickCount

extern "C" int NetDirectSock_Send(unsigned int, unsigned short, const unsigned char *data, int length)
{
    sent.push_back(std::string((const char *)data,length)); return length;
}
extern "C" int NetDirectSock_Resolve(const char *, unsigned int *ip) { *ip=0; return 0; }
extern "C" const char *NetDirectSock_LastError(void) { return "test"; }
extern "C" void NetDirectNat_Punch(unsigned int, unsigned short) {}

static int checks, failures;
static void Check(bool ok,const char *label)
{
    ++checks; if(!ok) ++failures;
    printf("%s %s\n",ok ? "PASS" : "FAIL",label);
}
static void Reset(void)
{
    memset(&ix_playlists,0,sizeof(ix_playlists)); memset(&ix_join,0,sizeof(ix_join));
    ix_addrGen=1; ix_ip=inet_addr("127.0.0.1"); ix_port=28810; testNow=1000; sent.clear();
}
static int Packet(const std::string &packet,unsigned int ip=0,unsigned short port=0)
{
    return NetDirectIndex_TakePacket(ip ? ip : ix_ip,port ? port : htons(ix_port),
                                    (const unsigned char *)packet.data(),(int)packet.size());
}
static std::string Row(int index,const char *revision,const char *nonce=0,
                       const std::string &modes="tdm",const std::string &maps="mp_raid,mp_slums",
                       const std::string &name="Catalog")
{
    static const char *ids[]={"tdm","ffa","objective","party"};
    char number[8]; sprintf(number,"%d",index);
    return std::string("T6IX1 playlist ")+(nonce ? nonce : ix_playlists.nonce)+" "+revision+" "+number+"\n"+
           ids[index]+"\n"+name+"\n"+modes+"\n"+maps;
}
static std::string Row2(int index,int count,const char *revision,const std::string &id="",const std::string &name="Dynamic")
{
    return std::string("T6IX1 playlist2 ")+ix_playlists.nonce+" "+revision+" "+std::to_string(index)+" "+std::to_string(count)+"\n"+
        (id.empty() ? "custom_"+std::to_string(index):id)+"\n"+name+"\ntdm,dom\nmp_raid,mp_slums";
}
static void AllRows(const char *revision,const char *name="Catalog")
{
    for(int i=0;i<4;++i) Packet(Row(i,revision,0,"tdm","mp_raid,mp_slums",name));
}
static bool Revision(const char *expected)
{
    char revision[17]; NetDirectIndex_GetPlaylistRevision(revision,sizeof(revision)); return !strcmp(revision,expected);
}
static bool Name(const char *expected)
{
    NetDirectIndexPlaylist row={}; return NetDirectIndex_GetPlaylist(0,&row) && !strcmp(row.name,expected);
}
static void RejectRow(const std::string &modes,const std::string &maps,const std::string &name,const char *label)
{
    Reset(); NetDirectIndex_RequestPlaylists(); Packet(Row(0,"1111111111111111",0,modes,maps,name));
    Check(ix_playlists.mask==0 && !ix_playlists.answered,label);
}

int main(void)
{
    const char *a="1111111111111111", *b="2222222222222222";
    Reset(); NetDirectIndex_RequestPlaylists();
    const std::string firstNonce=ix_playlists.nonce;
    Check(sent.size()==1 && sent[0].find("T6IX1 playlists2 ")==0,"request emitted with nonce");
    Packet(Row(0,a),inet_addr("127.0.0.2"));
    Check(!ix_playlists.mask,"wrong-source IP rejected");
    Packet(Row(0,a),ix_ip,htons(ix_port+1));
    Check(!ix_playlists.mask,"wrong-source port rejected");
    Packet(Row(0,a,"not_the_nonce"));
    Check(!ix_playlists.mask,"wrong nonce rejected");
    Packet(Row(0,a)); Packet(Row(1,a)); Packet(Row(2,a));
    NetDirectIndexPlaylist row={};
    Check(!NetDirectIndex_GetPlaylist(0,&row) && Revision(""),"initial partial generation remains unpublished");
    Packet(Row(3,b));
    Check(ix_playlists.mask==8 && Revision(""),"new revision discards partial preceding generation");
    Packet(Row(0,b)); Packet(Row(1,b)); Packet(Row(2,b));
    Check(Name("Catalog") && Revision(b),"all four matching rows publish atomically");
    Packet(Row(0,a,firstNonce.c_str(),"tdm","mp_raid","Late"));
    Check(Name("Catalog") && Revision(b),"unsolicited stale reply cannot replace published generation");

    testNow+=60001; NetDirectIndex_RequestPlaylists();
    Check(ix_playlists.waiting && firstNonce!=ix_playlists.nonce,"TTL refresh starts new nonce");
    Packet(Row(0,a,firstNonce.c_str(),"tdm","mp_raid","Stale"));
    Check(!ix_playlists.mask,"old nonce rejected while new refresh pending");
    for(int i=0;i<3;++i) Packet(Row(i,a,0,"dm","mp_hijacked","Updated"));
    Check(Name("Catalog") && Revision(b),"refresh partial rows retain complete previous catalog");
    Packet(Row(3,a,0,"dm","mp_hijacked","Updated"));
    Check(Name("Updated") && Revision(a),"complete addressed refresh publishes changed catalog");

    NetDirectIndex_SetPlaylistRevision(b); NetDirectIndex_RequestPlaylists();
    Check(!NetDirectIndex_GetPlaylist(0,&row),"wanted revision hides a different cached catalog");
    Packet(Row(0,a));
    Check(!ix_playlists.mask,"wanted revision rejects other revision replies");
    AllRows(b,"Pinned");
    Check(Revision(b) && Name("Pinned"),"exact requested revision publishes");
    const size_t sendsPinned=sent.size(); testNow+=120000; NetDirectIndex_RequestPlaylists();
    Check(sent.size()==sendsPinned,"pinned immutable revision does not refresh to current");

    ++ix_addrGen; ix_ip=inet_addr("127.0.0.3"); ++testNow; NetDirectIndex_RequestPlaylists();
    Check(!NetDirectIndex_GetPlaylist(0,&row) && Revision(""),"address change invalidates old catalog");
    Check(!strcmp(ix_playlists.wanted,b),"address change retains exact desired revision");
    Packet(Row(0,b),inet_addr("127.0.0.1"));
    Check(!ix_playlists.mask,"previous indexer source rejected after address change");
    AllRows(b,"NewAddress"); Check(Name("NewAddress"),"new indexer can satisfy preserved requested revision");

    NetDirectIndex_SetPlaylistRevision("legacy"); const size_t beforeLegacy=sent.size();
    NetDirectIndex_RequestPlaylists();
    Check(!NetDirectIndex_GetPlaylist(0,&row) && Revision("") && sent.size()==beforeLegacy,
          "legacy host forces fallback despite cached remote config");
    NetDirectIndex_SetPlaylistRevision(""); ++testNow; NetDirectIndex_RequestPlaylists(); AllRows(a,"CurrentAgain");
    Check(Name("CurrentAgain") && Revision(a),"leaving legacy mode restores current remote catalog");

    RejectRow("tdm,","mp_raid","OK","empty trailing CSV token rejected");
    RejectRow("tdm,,dm","mp_raid","OK","empty middle CSV token rejected");
    RejectRow("tdm;quit","mp_raid","OK","CSV command punctuation rejected");
    RejectRow(std::string(64,'a'),"mp_raid","OK","64-character token rejected");
    RejectRow("tdm",std::string(1024,'a'),"OK","oversized map CSV rejected");
    RejectRow("tdm","mp_raid",std::string(64,'N'),"64-character playlist name rejected");
    std::string modes; for(int i=0;i<25;++i) { if(i) modes+=','; modes+="m"+std::to_string(i); }
    RejectRow(modes,"mp_raid","OK","more than 24 mode tokens rejected");

    // Authoritative rendezvous metadata supersedes browser hints. Explicit
    // empty mm differs from an old server that sends no metadata at all.
    Reset(); NetDirectIndex_RequestJoin("abc123",0,"");
    Packet(std::string("T6IX1 joinok abc123 127.0.0.1 4976 lobby direct\n\\mm\\objective\\mmrev\\")+b,
           inet_addr("127.0.0.2"));
    Check(NetDirectIndex_JoinState()==NETDIRECT_INDEX_WAITING,"wrong-source join metadata rejected");
    Packet(std::string("T6IX1 joinok other 127.0.0.1 4976 lobby direct\n\\mm\\objective\\mmrev\\")+b);
    Check(NetDirectIndex_JoinState()==NETDIRECT_INDEX_WAITING,"join metadata for another listing rejected");
    Packet(std::string("T6IX1 joinok abc123 127.0.0.1 4976 lobby direct\n\\mm\\objective\\mmrev\\")+b);
    char id[16],revision[17];
    Check(NetDirectIndex_JoinState()==NETDIRECT_INDEX_DONE &&
          NetDirectIndex_GetJoinMatchmaking(id,sizeof(id),revision,sizeof(revision)) &&
          !strcmp(id,"objective") && !strcmp(revision,b),"join returns authoritative playlist id and exact revision");
    NetDirectIndex_RequestJoin("abc123",1,"");
    Check(!NetDirectIndex_GetJoinMatchmaking(id,sizeof(id),revision,sizeof(revision)),"new relay request clears preceding join metadata");
    Packet("T6IX1 joinok abc123 127.0.0.1 4976 match relay\n\\mm\\\\mmrev\\");
    Check(NetDirectIndex_GetJoinMatchmaking(id,sizeof(id),revision,sizeof(revision)) && !id[0] && !revision[0],
          "explicit ordinary-session metadata clears stale matchmaking hint");
    NetDirectIndex_RequestJoin("abc123",0,""); Packet("T6IX1 joinok abc123 127.0.0.1 4976 lobby direct");
    Check(NetDirectIndex_JoinState()==NETDIRECT_INDEX_DONE &&
          !NetDirectIndex_GetJoinMatchmaking(id,sizeof(id),revision,sizeof(revision)),"old joinok without body retains legacy compatibility");
    NetDirectIndex_RequestJoin("abc123",0,""); Packet("T6IX1 joinok abc123 127.0.0.1 4976 lobby direct\n\\mm\\zm\\mmrev\\");
    Check(NetDirectIndex_GetJoinMatchmaking(id,sizeof(id),revision,sizeof(revision)) && !strcmp(id,"zm"),"zombie matchmaking marker accepted");
    Check(NetDirectIndex_GetJoinModded()==-1,"older join metadata requires fresh list policy verification");
    NetDirectIndex_RequestJoin("abc123",0,""); Packet("T6IX1 joinok abc123 127.0.0.1 4976 lobby direct\n\\mm\\zm\\mmrev\\\\mods\\1");
    Check(NetDirectIndex_GetJoinModded()==1,"authoritative script/mod policy follows current rendezvous");
    NetDirectIndex_RequestJoin("abc123",0,""); Packet("T6IX1 joinok abc123 127.0.0.1 4976 lobby direct\n\\mm\\zm\\mmrev\\\\mods\\0");
    Check(NetDirectIndex_GetJoinModded()==0,"clean matchmaking policy accepted");
    NetDirectIndex_RequestJoin("abc123",0,""); Packet("T6IX1 joinok abc123 127.0.0.1 4976 lobby direct\n\\mm\\zm\\mmrev\\\\mods\\x");
    Check(NetDirectIndex_JoinState()==NETDIRECT_INDEX_FAILED,"malformed current mod policy fails closed");
    NetDirectIndex_RequestJoin("abc123",0,""); Packet("T6IX1 joinok abc123 127.0.0.1 4976 lobby direct\n\\mm\\party\\mmrev\\nothex");
    Check(NetDirectIndex_JoinState()==NETDIRECT_INDEX_FAILED,"malformed authoritative revision fails join");
    NetDirectIndex_RequestJoin("abc123",0,""); Packet("T6IX1 joinok abc123 127.0.0.1 4976 lobby direct\n\\mm\\party\\mm\\tdm");
    Check(NetDirectIndex_JoinState()==NETDIRECT_INDEX_FAILED,"duplicate authoritative playlist key fails join");
    NetDirectIndex_RequestJoin("abc123",0,""); Packet(std::string("T6IX1 joinok abc123 127.0.0.1 4976 lobby direct\n\\mmrev\\")+b);
    Check(NetDirectIndex_JoinState()==NETDIRECT_INDEX_FAILED,"revision without authoritative playlist id fails join");
    NetDirectIndex_RequestJoin("abc123",0,""); Packet(std::string("T6IX1 joinok abc123 127.0.0.1 4976 lobby direct\n\\mm\\\\mmrev\\")+b);
    Check(NetDirectIndex_JoinState()==NETDIRECT_INDEX_FAILED,"ordinary session cannot claim a matchmaking revision");
    // Version 2 publishes the count-bearing catalog as a single immutable set.
    Reset(); NetDirectIndex_RequestPlaylists(); Packet(Row2(0,1,a,"abcdefghijklmno"));
    Check(ix_playlists.count==1 && Revision(a) && NetDirectIndex_HasPlaylist("abcdefghijklmno"),"one custom playlist and 15-byte stable ID publish");
    Check(!NetDirectIndex_GetPlaylist(1,&row),"single-row catalog has no fixed extra rows");
    Reset(); NetDirectIndex_RequestPlaylists();
    for(int i=9;i>0;--i) Packet(Row2(i,10,a));
    Check(!ix_playlists.answered && Revision(""),"ten-row out-of-order catalog stays hidden while incomplete");
    Packet(Row2(0,10,a));
    Check(ix_playlists.count==10 && NetDirectIndex_GetPlaylist(9,&row) && !strcmp(row.id,"custom_9"),"ten playlists publish atomically in declared order");
    testNow+=60001; NetDirectIndex_RequestPlaylists();
    for(int i=0;i<31;++i) Packet(Row2(i,32,b));
    Check(ix_playlists.mask==0x7fffffffu && ix_playlists.count==10 && Revision(a),"31 of 32 new rows retain previous complete catalog");
    Packet(Row2(31,32,b));
    Check(ix_playlists.mask==0xffffffffu && ix_playlists.count==32 && Revision(b),"32nd row publishes with unsigned full-width completion mask");
    NetDirectIndexPlaylist rows[32];
    Check(NetDirectIndex_CopyPlaylists(rows,32,revision,sizeof(revision))==32 && !strcmp(revision,b) && !strcmp(rows[31].id,"custom_31"),"native consumers copy all rows and revision under one lock");
    Check(NetDirectIndex_CopyPlaylists(rows,31,revision,sizeof(revision))==0 && !revision[0],"native consumers cannot receive a truncated snapshot");
    int count=0;
    Check(NetDirectIndex_GetPlaylistSnapshot(31,&row,revision,sizeof(revision),&count) && count==32 && !strcmp(revision,b),"Lua row receives matching count and revision metadata");
    Check(!NetDirectIndex_HasPlaylist("absent"),"authoritative join cannot find a missing ID in the revision");
    testNow+=60001; NetDirectIndex_RequestPlaylists(); Packet(Row2(0,1,a));
    Check(ix_playlists.count==1 && !NetDirectIndex_GetPlaylist(1,&row),"shrinking a catalog removes old tail entries");

    Reset(); NetDirectIndex_RequestPlaylists(); Packet(Row2(0,2,a,"same")); Packet(Row2(1,2,a,"same"));
    Check(ix_playlists.mask==1 && !ix_playlists.answered,"duplicate stable IDs across rows cannot publish");
    Packet(Row2(1,2,a,"different")); Check(ix_playlists.count==2,"corrected unique row completes pending revision");
    Reset(); NetDirectIndex_RequestPlaylists(); Packet(Row2(0,2,a,"first")); Packet(Row2(0,2,a,"changed"));
    Packet(Row2(1,2,a,"second"));
    Check(NetDirectIndex_GetPlaylist(0,&row) && !strcmp(row.id,"first"),"conflicting duplicate row cannot rewrite an accepted revision row");
    const char *badIds[]={"zm","UPPER","0first","has-dash","abcdefghijklmnop"};
    for(const char *badId:badIds) {
        Reset(); NetDirectIndex_RequestPlaylists(); Packet(Row2(0,1,a,badId));
        Check(!ix_playlists.mask && !ix_playlists.answered,"invalid or reserved custom stable ID rejected");
    }
    const char *badCounts[]={"0","33","-1","01","2x"};
    for(const char *badCount:badCounts) {
        Reset(); NetDirectIndex_RequestPlaylists();
        Packet(std::string("T6IX1 playlist2 ")+ix_playlists.nonce+" "+a+" 0 "+badCount+"\ncustom\nName\ntdm\nmp_raid");
        Check(!ix_playlists.mask && !ix_playlists.answered,"invalid or out-of-range count rejected");
    }
    Reset(); NetDirectIndex_RequestPlaylists(); Packet(Row2(2,2,a));
    Check(!ix_playlists.mask,"row index must be less than declared count");
    Packet(Row2(0,2,a)); Packet(Row2(1,3,a));
    Check(ix_playlists.mask==1 && !ix_playlists.answered,"inconsistent count within the same revision rejected");
    Reset(); NetDirectIndex_RequestPlaylists();
    Packet(Row2(0,1,a),inet_addr("127.0.0.2")); Check(!ix_playlists.mask,"version2 response still requires trusted indexer source");
    testNow+=1501;NetDirectIndex_RequestPlaylists();testNow+=1501;NetDirectIndex_RequestPlaylists();
    bool legacyRequest=false;for(const std::string& packet:sent) if(packet.find("T6IX1 playlists ")==0) legacyRequest=true;
    Check(legacyRequest,"retries probe canonical legacy protocol for an older indexer");
    AllRows(a); Check(ix_playlists.count==4 && Revision(a),"legacy fallback remains exactly the four canonical IDs");
    Reset();NetDirectIndex_RequestJoin("abc123",0,"");
    Packet(std::string("T6IX1 joinok abc123 127.0.0.1 4976 lobby direct\n\\mm\\custom_10\\mmrev\\")+a);
    Check(NetDirectIndex_JoinState()==NETDIRECT_INDEX_DONE && NetDirectIndex_GetJoinMatchmaking(id,sizeof(id),revision,sizeof(revision)) && !strcmp(id,"custom_10"),"custom authoritative join ID accepted with an exact revision");
    NetDirectIndex_RequestJoin("abc123",0,"");Packet("T6IX1 joinok abc123 127.0.0.1 4976 lobby direct\n\\mm\\custom_10\\mmrev\\");
    Check(NetDirectIndex_JoinState()==NETDIRECT_INDEX_FAILED,"custom authoritative join ID cannot use ambiguous legacy fallback");
    Reset();NetDirectIndex_RequestPlaylists();Packet(Row2(0,1,a,"custom_image"));
    Check(NetDirectIndex_GetPlaylist(0,&row) && !strcmp(row.icon,"playlist_generic_01"),"older four-line version2 body receives safe default stock icon");
    static const char *stockIcons[]={"playlist_generic_01","playlist_standard","playlist_party","playlist_tdm","playlist_ffa",
        "playlist_domination","playlist_search_destroy","playlist_ctf","playlist_headquarters","playlist_demolition",
        "playlist_koth","playlist_kill_confirm","playlist_sharpshooter","playlist_sticks_and_stones","playlist_one_chamber","playlist_gungame"};
    for(const char *icon:stockIcons) {
        Reset();NetDirectIndex_RequestPlaylists();Packet(Row2(0,1,a,"custom_image")+"\n"+icon);
        Check(NetDirectIndex_GetPlaylist(0,&row) && !strcmp(row.icon,icon),"verified optional stock material icon accepted");
    }
    const std::string badIcons[]={"../remote/path","unknown_material",std::string(64,'a'),"playlist_tdm\nextra"};
    for(const std::string &icon:badIcons) {
        Reset();NetDirectIndex_RequestPlaylists();Packet(Row2(0,1,a,"custom_image")+"\n"+icon);
        Check(NetDirectIndex_GetPlaylist(0,&row) && !strcmp(row.icon,"playlist_generic_01"),"untrusted or oversized icon never resolves arbitrary image path");
    }
    Reset();NetDirectIndex_RequestPlaylists();AllRows(a);
    Check(NetDirectIndex_GetPlaylist(0,&row) && !strcmp(row.icon,"playlist_tdm"),"legacy canonical protocol retains its existing default material");
    std::string previousNonce=ix_playlists.nonce;
    NetDirectIndex_RefreshPlaylists();
    Check(previousNonce!=ix_playlists.nonce && !NetDirectIndex_GetPlaylist(0,&row),"dedicated rotation forces a new nonce and cannot use the cached catalog");
    Packet(Row(0,b,previousNonce.c_str()));
    Check(!NetDirectIndex_GetPlaylist(0,&row),"previous catalog request cannot satisfy next-round refresh");
    Packet(Row2(0,1,b,"next_round"));
    Check(NetDirectIndex_GetPlaylist(0,&row) && !strcmp(row.id,"next_round") && Revision(b),"fresh complete live catalog becomes available for next-round selection");
    Check(!NetDirectIndex_HasPlaylist("tdm"),"removed playlist cannot persist through dedicated next-round refresh");
    printf("RESULT %d checks, %d failures\n",checks,failures);
    return failures ? 1 : 0;
}
