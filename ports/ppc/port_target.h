#ifndef UNC_PORT_TARGET_H
#define UNC_PORT_TARGET_H

/* Define UNC_PPC_TARGET consistently across the entire build. */
#define UNC_PPC_WIIU 1
#define UNC_PPC_PS3 2
#define UNC_PPC_X360 3
#ifndef UNC_PPC_TARGET
#define UNC_PPC_TARGET UNC_PPC_WIIU
#endif

#if UNC_PPC_TARGET == UNC_PPC_WIIU
#define UNC_DIRECTORY_ID "wiiu"
#define UNC_PLAYER_ID "WIIU"
#define UNC_WIIU_FOLLOWER 1
#elif UNC_PPC_TARGET == UNC_PPC_PS3
#define UNC_DIRECTORY_ID "ps3"
#define UNC_PLAYER_ID "PS3"
#define UNC_WIIU_FOLLOWER 0
#elif UNC_PPC_TARGET == UNC_PPC_X360
#define UNC_DIRECTORY_ID "xbox"
#define UNC_PLAYER_ID "XBOX"
#define UNC_WIIU_FOLLOWER 0
#else
#error Unknown UNC PowerPC target
#endif
#endif
