#include "unc_badges.h"
#include <cassert>
#include <cstring>
int main() {
    const char *codes[] = {"PS3","XBOX","WIIU","APK","IOS","PC","MAC","LIN","VITA","LHH","NX","NX2","X360"};
    for (auto id : codes) {
        auto badge = UncFindBadge(id,false);
        assert(badge && UncFindBadge(badge->shortcut,true) == badge);
        assert(!strncmp(badge->token,"^Bunc_",6));
        assert(badge->token[strlen(badge->token)-1]=='^');
    }
    for (auto &badge : uncBadges) {
        assert(UncFindBadge(badge.shortcut,true) == &badge);
        assert(strncmp(badge.material,"menu_unc_",9)==0);
    }
    assert(!strcmp(UncFindBadge("unc_android",true)->material,UncFindBadge("APK",false)->material));
    assert(!strcmp(UncFindBadge("unc_switch",true)->material,UncFindBadge("NX",false)->material));
    assert(!UncFindBadge("UNK",false) && !UncFindBadge(nullptr,false));
    assert(!UncFindBadge("unc_vita^",true) && !UncFindBadge("unc_../",true));
    assert(!UncFindBadge("actionbutton",true) && !UncFindBadge("unc_",true));
}
