#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../include/shell_input.h"
#include "../include/jobs.h"


char launchDir[256];
char lastPwd[256];
char LOG_FILE[300];

void debugParsing(shellCmd* cmd) {
    for (int i=0;i<cmd->cnt;i++) {
        cmdGroup* grp = cmd->children[i];

        printf("--Group start--\n");
        printf("Background: %s\n", grp->background ? "Yes" : "No");
        
        for (int j=0;j<grp->cnt;j++) {
            atomic* atom = grp->children[j];

            printf("--Atomic start--\n");

            for (int k=0;k<atom->cnt;k++) {
                printf("'%s' ", atom->children[k]);
            }
            printf("\n");
    
            printf("--Atomic end--\n");
        }

        printf("--Group end--\n");
    }
}

int main() {
    getcwd(launchDir, sizeof(char)*256);
    snprintf(LOG_FILE, sizeof(LOG_FILE), "%s/shell_log", launchDir);
    loadLogs();
    jobs_init();

    while (1) {
        showPrompt(launchDir);

        shellCmd* inputs = getInput();
    // debugParsing(inputs);

        if (!inputs) {
            printf("Invalid Syntax!\n");
            continue;
        }

        executeShellCmd(inputs);
        // debugParsing(inputs);
    }

    return 0;
}