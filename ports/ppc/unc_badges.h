/* UI1. The freestanding build always links unc_badges.c. Existing isolated
 * host mocks include one source file at a time. test_userinfo links the real
 * new module and exercises both sides in test_badges.inc. */
#ifndef UNC_PLATFORM_BADGES_H
#define UNC_PLATFORM_BADGES_H
#if defined(UB_NET_IO) || defined(UNC_BADGES_TEST)
const char *unc_badge_userinfo(int local,int mask,const char *info);
void unc_badge_select(const char *plat);
void unc_badge_reset(void);
void unc_badge_frame(void);
int unc_badge_command(int local,int count,const char *const *words);
void unc_badge_sv_info(int slot,const char *info);
void unc_badge_sv_new_game(void);
void unc_badge_sv_gamestate(void);
void unc_badge_sv_tick(int count);
#else
#define unc_badge_userinfo(local,mask,info) (info)
#define unc_badge_select(plat) ((void)0)
#define unc_badge_reset() ((void)0)
#define unc_badge_frame() ((void)0)
#define unc_badge_command(local,count,words) 0
#define unc_badge_sv_info(slot,info) ((void)0)
#define unc_badge_sv_new_game() ((void)0)
#define unc_badge_sv_gamestate() ((void)0)
#define unc_badge_sv_tick(count) ((void)0)
#endif
#endif
