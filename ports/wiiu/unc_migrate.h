/* F148: host migration, the follower. What unc_migrate.c (the protocol) and unc_migrate_game.c (the game's side) share. */
#ifndef UB_UNC_MIGRATE_H
#define UB_UNC_MIGRATE_H
#ifdef __cplusplus
extern "C" {
#endif
#include "endpoint.h"
typedef unsigned long long U64;
/* why something was not taken; the first fourteen are the reasons vectors.json names */
enum{MIG_OK,MIG_FORM,MIG_SESSION,MIG_TAG,MIG_XUID,MIG_ELECTORATE,MIG_EPOCH,MIG_SERIAL,MIG_CANDIDATE,MIG_ELECTION_EPOCH,MIG_MASK,MIG_ROUND,MIG_OFFSET,MIG_SENDER,
     MIG_ROSTER,MIG_COUNT,MIG_EMPTY,MIG_SLOT,MIG_CONFLICT,MIG_SECURITY,MIG_ADDRESS,MIG_NOT_OURS,MIG_STATE,MIG_IDENTITY,MIG_UNKNOWN,MIG_SUCCESSOR};
/* MIG_DISARMED is reserved for historical vector files. Retire now permits a fresh roster. */
enum{MIG_IDLE,MIG_STANDBY,MIG_ELECTING,MIG_DECIDED,MIG_ENDED,MIG_DISARMED};
/* mig_status: the state, the last refusal and what it was (an operation's number, 50 a probe, 100 a command), datagrams
   taken and refused, the roster epoch, the election epoch, the voter mask */
enum{MIG_ST_STATE,MIG_ST_LAST,MIG_ST_LAST_KIND,MIG_ST_TAKEN,MIG_ST_REFUSED,MIG_ST_EPOCH,MIG_ST_ELECTION,MIG_ST_VOTERS};
typedef struct{U32 ip,port;U64 xuid;int slot;U8 session[8];}MigDecision;

/* the protocol */
int mig_command(int argc,const char*const*w,U32 now);
int mig_receive(U32 ip,U32 port,const U8*d,int n,U32 now);
void mig_frame(U32 now,int game_traffic);
int mig_decision(MigDecision*out);
int mig_proof(U32 challenge,U32 now,char*out);
int mig_proof_target(U32 ip,U32 port);
int mig_state(void),mig_pending(void),mig_standing(void),mig_excluded(void),mig_last(void);
void mig_reset(void);
int mig_has_session(void),mig_private_ip(U32 ip);
U32 mig_replacement_epoch(void);
extern volatile U32 mig_status[8];

/* the game's side */
int mig_env_send(U32 ip,U32 port,const U8*bytes,int n);      /* a datagram from the socket the match uses */
void mig_env_reliable(const char*text);                       /* a reliable command to the host */
int mig_env_test_mode(void);                                  /* eligible LAN / loopback connection */
int mig_env_host(U32 ip,U32 port);                            /* current game endpoint, independent of roster */
int mig_env_crash_test(void);                                 /* an election may open on losing the host with no Offer */
int mig_env_self(void);                                       /* this player's slot in the match, or -1 where the game does not know it */
int mig_env_is_me(U64 xuid);                                  /* is this XUID this player's, as the host knows it? */
#ifdef __cplusplus
}
#endif
#endif
