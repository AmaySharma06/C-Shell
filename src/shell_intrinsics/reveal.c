#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <dirent.h>
#include "reveal.h"
#include "shell_input.h"

int cmp (const void* a, const void* b) {
    return strcmp(*(char**)a, *(char**) b);
}

char** ls(char* path, bool a, int* len) {
    DIR* dir = opendir(path);

    if (!dir) {
        return NULL;
    }

    struct dirent* entry;

    char** entries = (char**) malloc(sizeof(char*)*256);
    int entriesPtr = 0;

    while (entriesPtr < 256) {
        entry = readdir(dir);
        if (!entry) {
            break;
        }

        if (entry->d_name[0] != '.' || a) {
            entries[entriesPtr] = (char*) malloc(sizeof(char)*256);

            strcpy(entries[entriesPtr], entry->d_name);
            entriesPtr++;
        }
    }

    *len = entriesPtr;

    return entries;
}

void reveal(char** inputStrings, int inputStringsLen, char* launchDir, char lastPwd[]) {
    inputStringsLen--;
    char* cwd = (char*) malloc(sizeof(char)*256);
    
    bool l = false, a = false;

    int start = 1;

    for (;start<inputStringsLen;start++) {
        if (inputStrings[start][0] != '-' || inputStrings[start][1] == '\0') {
            break;
        }

        char* ch = inputStrings[start];

        while (*ch!='\0') {
            if (!l && *ch == 'l') {
                l = true;
            }
            else if (!a && *ch == 'a') {
                a = true;
            }   
            ch++;
        }
    }

    if (inputStringsLen-start > 1) {
        printf("Invalid Syntax!\n");
        return;
    }

    getcwd(cwd, sizeof(char)*256);
    char target[256];
    char* input = start < inputStringsLen ? inputStrings[start] : NULL;

    if (input == NULL) {
        strcpy(target, cwd);
    }
    else if (!strcmp(input, "~")) {
        strcpy(target, launchDir);
    }
    else if (!strcmp(input, ".")) {
        strcpy(target, cwd);
    }
    else if (!strcmp(input, "-")) {
        if (lastPwd[0] == '\0') {
            return;
        }
        strcpy(target, lastPwd);
    }
    else if (!strcmp(input, "")) {
        strcpy(target, cwd);
    }
    else {
        strcpy(target, input);
    }

    int n = 0;

    char* sep = l ? "\n" : " ";

    char** entries = ls(target, a, &n);

    if (!entries) {
        printf("No such directory!\n");
        return;
    }

    qsort(entries, n, sizeof(char*), cmp);

    for (int i=0;i<n;i++) {
        printf("%s%s", entries[i], sep);
    }

    if (sep[0] == ' ') printf("\n");
}
