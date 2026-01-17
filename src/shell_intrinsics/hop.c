#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include "shell_input.h"
#include "hop.h"

void hop(char** inputStrings, int inputStringsLen, char* launchDir, char lastPwd[]) {
    inputStringsLen--; // Adjusting for the NULL
    char* cwd = (char*) malloc(sizeof(char)*256);
    
    for (int i=1;i<inputStringsLen;i++) {
        getcwd(cwd, sizeof(char)*256);
        char* input = inputStrings[i];
        char target[256];

        if (!strcmp(input, "~")) {
            strcpy(target, launchDir);
        }
        else if (!strcmp(input, ".")) {
            continue;
        }
        else if (!strcmp(input, "-")) {
            if (lastPwd[0] == '\0') {
                continue;
            }
            strcpy(target, lastPwd);
        }
        else {
            strcpy(target, input);
        }

        if (chdir(target) == -1) {
            printf("No such directory!\n");
        }
        
        strcpy(lastPwd, cwd);
    }
}
