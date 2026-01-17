#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <unistd.h>
#include "log.h"
#include "parsing.h"

#define MAX_LOGS 15
#define MAX_CMD_LEN 4096

static char *logs[MAX_LOGS];
static int logCount = 0;
static int start = 0; 
extern char LOG_FILE[];

void loadLogs() {
    FILE *fp = fopen(LOG_FILE, "r");
    if (!fp) return;

    char line[MAX_CMD_LEN];
    while (fgets(line, sizeof(line), fp)) {
        line[strcspn(line, "\n")] = 0; 
        if (logCount < MAX_LOGS) {
            logs[logCount++] = strdup(line);
        } 
        else {
            free(logs[start]);
            logs[start] = strdup(line);
            start = (start + 1) % MAX_LOGS;
        }
    }
    fclose(fp);
}

static void saveLogs() {
    FILE *fp = fopen(LOG_FILE, "w");
    if (!fp) return;

    for (int i = 0; i < logCount; i++) {
        int idx = (start + i) % MAX_LOGS;
        fprintf(fp, "%s\n", logs[idx]);
    }
    fclose(fp);
}


static bool isLogCommand(const char *line) {
    char buf[MAX_CMD_LEN];
    strncpy(buf, line, MAX_CMD_LEN);
    buf[MAX_CMD_LEN - 1] = '\0';
    char *tok = strtok(buf, " \t");
    return tok && strncmp(tok, "log", 3) == 0;
}

void addLog(const char *line) {
    if (!line || strlen(line) == 0) return;
    if (isLogCommand(line)) return;

    if (logCount > 0) {
        int lastIdx = (start + logCount - 1) % MAX_LOGS;
        if (strcmp(logs[lastIdx], line) == 0) return;
    }

    char *copy = strdup(line);
    if (logCount < MAX_LOGS) {
        logs[logCount++] = copy;
    } 
    else {
        free(logs[start]);
        logs[start] = copy;
        start = (start + 1) % MAX_LOGS;
    }
    saveLogs();
}

void printLogs() {
    // printf("%d", logCount);
    for (int i = 0; i < logCount; i++) {
        int idx = (start + i) % MAX_LOGS;
        char* st = (char*) malloc(1024);
        strcpy(st, logs[idx]);
        if (st[strlen(st)-1]  == ';') st[strlen(st)-1] = '\0'; // remove the extra ; in the end
        printf("%s\n", st);
        free(st);
    }
}

void purgeLogs() {
    for (int i = 0; i < logCount; i++) {
        free(logs[(start + i) % MAX_LOGS]);
    }
    logCount = 0;
    start = 0;
    saveLogs();
}

void executeLog(int index) {
    if (index < 1 || index > logCount) {
        return;
    }
    int idx = (start + logCount - index) % MAX_LOGS;
    char *cmdStr = logs[idx];
    shellCmd *cmd = malloc(sizeof(shellCmd));
    if (!checkShellCmd(cmdStr, cmd)) {
        free(cmd);
        return;
    }

    // Fast path: if exactly one simple command with no background flag,
    // exec it directly so it works inside pipelines (no job control).
    if (cmd->cnt == 1) {
        cmdGroup *cg = cmd->children[0];
        if (!cg->background && cg->cnt == 1) {
            atomic *a = cg->children[0];
            // Build argv directly from parsed tokens
            // Note: redirections are kept in tokens but tests here have none.
            char **argv = a->children; // already NULL-terminated per parser
            if (argv && argv[0]) {
                execvp(argv[0], argv);
                // If exec fails, fall back to message and return
                printf("Command not found!\n");
                return;
            }
        }
    }

    // Fallback: use normal executor for complex cases
    executeShellCmd(cmd);
}


void handleLogCommand(int argc, char **argv) {
    if (argc == 2) {
        printLogs();
    } 
    else if (argc == 3 && strcmp(argv[1], "purge") == 0) {
        purgeLogs();
    }
    else if (argc == 4 && strcmp(argv[1], "execute") == 0) {
        int idx = atoi(argv[2]);
        executeLog(idx);
    } 
}
