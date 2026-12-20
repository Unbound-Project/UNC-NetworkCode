#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include "../Game/Client/Executable/modules/cl_ui_pc/cl_local_stats_file.inc"

// The runner supplies a disposable LOCALAPPDATA and runs each phase in a fresh process.
int main(int argc, char **argv) {
    if (argc != 2) return 2;
    unsigned char *earned = UNC_LocalStats(0, 17, NULL);
    unsigned char *sandbox = UNC_LocalStats(1, 17, NULL);
    unsigned char *classes = UNC_LocalStats(2, 18, NULL);
    unsigned char *sandboxClasses = UNC_LocalStats(3, 18, NULL);
    if (!strcmp(argv[1], "write")) {
        if (earned[41] || sandbox[41]) return 3;
        classes[0x37ff] = 77;
        sandboxClasses[0x37ff] = 11;
        earned[41] = 23;
        sandbox[41] = 91;
        return 0; // exercise clean shutdown flush
    }
    if (!strcmp(argv[1], "read")) return earned[41] == 23 && sandbox[41] == 91 && classes[0x37ff] == 77 && sandboxClasses[0x37ff] == 11 ? 0 : 4;
    if (!strcmp(argv[1], "damaged")) {
        if (earned[41] || sandbox[41] != 91) return 5;
        earned[41] = 1;
        UNC_FlushLocalStats();
        return 0;
    }
    return 6;
}
