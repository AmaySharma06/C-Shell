#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#include "parsing.h"
#include "../../include/jobs.h"
extern char launchDir[256];
extern char lastPwd[256];

char* sanitize(char* string) {
    char* newString = (char*) malloc(sizeof(char)*(strlen(string)+1));
    char* ptr = newString;

    int n = strlen(string);
    string[n-1] = '\0'; // remove \n
    n--;

    if (string[n-1] != ';' && string[n-1] != '&') {
        string[n] = ';';
        string[n+1] = '\0'; 
    }
    
    for (char* i=string; *i != '\0'; i++) {
        if (*i == '\t' || *i == '\r' || *i == '\n') continue;

        if (*i == ' ') {
            char prev = (ptr > newString) ? *(ptr - 1) : '\0';
            while (*(i+1) == ' ') i++;  

            if ((prev == '>' || prev == '<') && *(i+1) != '>' && *(i+1) != '<' && *(i+1) != '\0') {
                continue;
            }

            if (*(i+1) != '\0' && ptr != newString) {
                *(ptr++) = ' ';
            }
        }
        else {
            *(ptr++) = *i;
        }
    }

    *ptr = '\0';
    return newString;
}

char** split(char* string, char ch, int* len) {
    // Known Bug: Messes up if leading spaces

    int cnt = 1;

    for (char *i = string; *i != '\0'; i++) {
        if (*i == ch) {
            cnt++;
        }
    }

    char** strings = (char**) malloc(cnt*sizeof(char*));
    int stringsPtr = 0;
    int stringsPtr2 = 0;

    for (int i=0;i<cnt;i++) {
        strings[i] = (char*) malloc(sizeof(char)*(strlen(string)+1));
    }

    for (char* ptr = string; *ptr != '\0'; ptr++) {
        if (*ptr == ch) {
            strings[stringsPtr][stringsPtr2] = '\0';
            stringsPtr2 = 0;
            stringsPtr++;
            continue;
        }
        strings[stringsPtr][stringsPtr2++] = *ptr;
    }

    strings[stringsPtr][stringsPtr2] = '\0';
    stringsPtr2 = 0;
    stringsPtr++;

    *len = cnt;

    return strings;
}

char* removeStraySpaces(char* string) {
    char* result = (char*) malloc(strlen(string) + 1);
    if (!result) return NULL;

    char* l = string;
    if (*string == '\0') {
        *result = '\0';
        return result;
    }
    char* r = string + strlen(string) - 1;
    char* p = result;

    while (*l == ' ') l++;
    while (r > l && *r == ' ') r--;

    while (l <= r) {
        *(p++) = *(l++);
    }
    
    *p = '\0';

    return result;
}

bool checkName(char* name) {
    if (!name || !strlen(name)) return false;

    char disallowed[] = "|&><;";

    for (char* c = name; *c != '\0'; c++) {
        for (char* i = disallowed; *i != '\0';i++) {
            if (*i == *c) {
                return false;
            }
        }
    }

    return true;
}

bool checkOutput(char* string) {
    char* start = string;

    if (*start == '>') {
        start++;
    }
    else {
        return false;
    }

    if (*start == ' ') start++;
    else if (*start == '>' && *(start+1) == ' ') start+=2;
    else if (*start == '>') start++;

    return checkName(start);
}

bool checkInput(char* string) {
    char* start = string;

    if (*start == '<') {
        start++;
    }
    else {
        return false;
    }

    if (*start == ' ') start++;

    return checkName(start);
}

bool checkAtomic(char* string, atomic* obj) {
    // Note to self: Terminates with a NULL so has one extra length.
    int len = 0;

    char** sep = split(string , ' ', &len);

    if (!checkName(sep[0])) return false;

    obj->cnt = len+1;
    obj->children = (char**) malloc(sizeof(char*)*(len+1));

    for (int i=0;i<len;i++) {
        obj->children[i] = (char*) malloc(sizeof(char)*32);
    }

    obj->children[len] = NULL;

    strcpy(obj->children[0], sep[0]);

    for (int i=1;i<len;i++) {
        char* s = sep[i];
        if (!(checkInput(s) || checkName(s) || checkOutput(s))) {
            return false;
        }
        strcpy(obj->children[i], sep[i]);
    }

    return true;
}

bool checkCmdGroup(char* string, cmdGroup* obj) {
    int len = 0;

    char** sep = split(string , '|', &len);

    for (int i=0;i<len;i++) {
        sep[i] = removeStraySpaces(sep[i]);
    }

    obj->cnt = len;
    obj->children = (atomic**) malloc(sizeof(atomic*)*len);

    for (int i=0;i<len;i++) {
        char* s = sep[i];

        obj->children[i] = (atomic*) malloc(sizeof(atomic));

        if (!checkAtomic(s, obj->children[i])) {
            return false;
        }
    }

    return true;
}

char** splitShellCmd(char* string, int* len) {
    int n = 0;

    for (char* it = string;*it!='\0';it++) {
        if (*it == ';' || *it == '&') {
            n++;
        }
    }

    char** strings = (char**) malloc(sizeof(char*)*(n+1));

    for (int i=0;i<n;i++) {
        strings[i] = (char*) malloc(sizeof(char)*(strlen(string)+1));
    }

    int ind = 0;
    char* currStr = strings[ind];
   
    for (char* it = string;*it!='\0';it++) {
        *(currStr++) = *it;
        if (*it == ';' || *it == '&') {
            *(currStr++) = '\0';
            strings[ind] = removeStraySpaces(strings[ind]);
            ind++;
            currStr = strings[ind];
        }
    }

    *(len) = n;

    return strings;
}

bool checkShellCmd(char* string, shellCmd* obj) {
    int n = 0;

    char** strings = splitShellCmd(string, &n);

    obj->cnt = n;
    obj->children = (cmdGroup**) malloc(sizeof(cmdGroup*)*n);

    for (int i=0;i<n;i++) {
        obj->children[i] = (cmdGroup*) malloc(sizeof(cmdGroup));
        obj->children[i]->background = (strings[i][strlen(strings[i])-1] == '&');
        
        strings[i][strlen(strings[i])-1] = '\0'; // Get rid of the & | ;
        strings[i] = removeStraySpaces(strings[i]);
        
        if (!checkCmdGroup(strings[i], obj->children[i])) return false;
    }

    return true;
}

char* getLastRedirection(char** inputStrings, int inputStringsLen, char type) {
    inputStringsLen--;
    char* result = NULL;

    for (int i = 0; i < inputStringsLen; i++) {
        if (type == '<' && inputStrings[i][0] == '<') {
            result = inputStrings[i] + 1; // skip <
        }
        else if (type == '>' && inputStrings[i][0] == '>') {
            if (inputStrings[i][1] == '>') {
                // handle ">>filename"
                result = inputStrings[i] + 2;
            } else {
                result = inputStrings[i] + 1;
            }
        }
    }
    // printf("%s\n", result);
    return result;
}

int redirectInput(const char* filename) {
    int fd = open(filename, O_RDONLY);
    if (fd < 0) {
    printf("No such file or directory\n");
        return -1;
    }

    if (dup2(fd, STDIN_FILENO) < 0) {
        printf("dup2 failed");
        close(fd);
        return -1;
    }

    close(fd);
    return 0;
}

int redirectOutput(const char* filename, int append) {
    int fd;
    if (append) {
        fd = open(filename, O_WRONLY | O_CREAT | O_APPEND, 0644);
    } else {
        fd = open(filename, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    }

    if (fd < 0) {
        printf("Could not open output file");
        return -1;
    }

    if (dup2(fd, STDOUT_FILENO) < 0) {
        printf("dup2 failed");
        close(fd);
        return -1;
    }

    close(fd);
    return 0;
}

void executeAtomic(cmdGroup* cg, atomic* atom) {
    char** inputStringsIn = atom->children;

    // O(n) and brittle, but too overworked to think anything else
    // Edit: I regret it.

    int stdin_copy = dup(STDIN_FILENO);
    int stdout_copy = dup(STDOUT_FILENO);

    char* inFile = (char*) malloc(256);
    char* outFile = (char*) malloc(256);


    char* t1 = getLastRedirection(inputStringsIn, atom->cnt, '<');
    if (t1) strcpy(inFile, t1);
    else inFile = NULL;

    char* t2 = getLastRedirection(inputStringsIn, atom->cnt, '>');
    if (t2) strcpy(outFile, t2);
    else outFile = NULL;

        // Removed debug line checking pids[0]
    // if (outFile) printf("out: %s\n", outFile);

    char** inputStrings = (char**) malloc(sizeof(char*) * atom->cnt);
    int ctr = 0;
    int append = 0;
    for (int i=0;i<atom->cnt-1;i++) {
        if ( ((inFile && (!strcmp(inFile, inputStringsIn[i]+1)))) || 
            ((outFile && (!strcmp(outFile, inputStringsIn[i]+2)))) ||  
            ((outFile && (!strcmp(outFile, inputStringsIn[i]+1)))) ) {
            append = outFile && !(strcmp(outFile, inputStringsIn[i]+2));
            continue;
        }

        inputStrings[ctr++] = strdup(inputStringsIn[i]);
    }
    inputStrings[ctr++] = NULL;

    for (int i=0;i<atom->cnt-1;i++) {
        free(inputStringsIn[i]);
    }

    free(inputStringsIn);

    // for (int i=0;i<ctr;i++) {
    //     printf("=>%s\n", inputStrings[i]);
    // }

    if (inFile) {
        if (redirectInput(inFile) < 0) {
            // Restore and abort execution immediately
            dup2(stdin_copy, STDIN_FILENO);
            dup2(stdout_copy, STDOUT_FILENO);
            close(stdin_copy);
            close(stdout_copy);
            return;
        }
    }
    if (outFile) {
        if (redirectOutput(outFile, append) < 0) {
            dup2(stdin_copy, STDIN_FILENO);
            dup2(stdout_copy, STDOUT_FILENO);
            close(stdin_copy);
            close(stdout_copy);
            return;
        }
    }

    if (!strcmp(inputStrings[0], "hop")) {
        hop(inputStrings, ctr, launchDir, lastPwd);
    }
    else if (!strcmp(inputStrings[0], "reveal")) {
        reveal(inputStrings, ctr, launchDir, lastPwd);
    }
    else if (!strcmp(inputStrings[0], "log")) {
        handleLogCommand(ctr, inputStrings);
    }
    else if (!strcmp(inputStrings[0], "activities")) {
        builtin_activities();
    }
    else if (!strcmp(inputStrings[0], "ping")) {
        builtin_ping(inputStrings, ctr);
    }
    else if (!strcmp(inputStrings[0], "fg")) {
        builtin_fg(inputStrings, ctr);
    }
    else if (!strcmp(inputStrings[0], "bg")) {
        builtin_bg(inputStrings, ctr);
    }
    else {
        execute(inputStrings, ctr, cg->background);
    }

    dup2(stdin_copy, STDIN_FILENO);
    dup2(stdout_copy, STDOUT_FILENO);
    close(stdin_copy);
    close(stdout_copy);
}

#define MAX_JOBS 128

typedef struct {
    int jobId;
    pid_t *pids;
    int numPids;
    char command[256];
    int active;
} BackgroundJob;

BackgroundJob jobs[MAX_JOBS];
int jobCount = 0;
int nextJobId = 1;

void addBackgroundJob(int jobId, pid_t *pids, int numPids, cmdGroup *cg) {
    if (jobCount >= MAX_JOBS) return;

    jobs[jobCount].jobId = jobId;
    jobs[jobCount].pids = malloc(sizeof(pid_t) * numPids);
    memcpy(jobs[jobCount].pids, pids, sizeof(pid_t) * numPids);
    jobs[jobCount].numPids = numPids;

    if (cg->children[0]->children[0]) {
        strncpy(jobs[jobCount].command, cg->children[0]->children[0], 255);
        jobs[jobCount].command[255] = '\0';
    } 
    else {
        strcpy(jobs[jobCount].command, "unknown");
    }

    jobs[jobCount].active = 1;
    jobCount++;

    printf("[%d] %d\n", jobId, pids[0]);
    fflush(stdout);
}

void checkBackgroundJobs() {
    for (int i = 0; i < jobCount; i++) {
        if (!jobs[i].active) continue;

        int allDone = 1;

        for (int j = 0; j < jobs[i].numPids; j++) {
            int status;
            pid_t result = waitpid(jobs[i].pids[j], &status, WNOHANG);

            if (result == 0) {
                allDone = 0; // still running
            } 
            else if (result > 0) {
                if (WIFEXITED(status)) {
                    printf("%s with pid %d exited normally\n",
                           jobs[i].command, jobs[i].pids[j]);
                } else {
                    printf("%s with pid %d exited abnormally\n",
                           jobs[i].command, jobs[i].pids[j]);
                }
                fflush(stdout);
            }
        }

        if (allDone) {
            jobs[i].active = 0;
            free(jobs[i].pids);
        }
    }
}
void executeCmdGroup(cmdGroup* cg) {
    int numCmds = cg->cnt;

    // Build a printable command string: join all tokens of each atomic
    char cmdline[512] = {0};
    for (int i = 0; i < numCmds; i++) {
        if (i) strncat(cmdline, " | ", sizeof(cmdline)-strlen(cmdline)-1);
        atomic *a = cg->children[i];
        for (int k = 0; k < a->cnt - 1; k++) { // skip trailing NULL
            if (k) strncat(cmdline, " ", sizeof(cmdline)-strlen(cmdline)-1);
            strncat(cmdline, a->children[k], sizeof(cmdline)-strlen(cmdline)-1);
        }
    }

    if (numCmds == 1 && !cg->background) {
        // Simple foreground case
        // If builtin, run in parent (preserve shell state like cd)
        const char *name = cg->children[0]->children[0];
        int is_builtin = (!strcmp(name, "hop") || !strcmp(name, "reveal") || !strcmp(name, "log") ||
                          !strcmp(name, "activities") || !strcmp(name, "ping") || !strcmp(name, "fg") || !strcmp(name, "bg"));
        // Treat 'log execute N' as an external so it can participate in pipelines/IO correctly
        if (!strcmp(name, "log")) {
            char **args = cg->children[0]->children;
            if (args[1] && !strcmp(args[1], "execute")) {
                is_builtin = 0;
            }
        }
        if (is_builtin) {
            executeAtomic(cg, cg->children[0]);
            return;
        }

        // External: run in its own process group and manage foreground
        pid_t pid = fork();
        if (pid == 0) {
            setpgid(0, 0);
            // Default signal handlers so Ctrl-C/Z work on job
            signal(SIGINT, SIG_DFL);
            signal(SIGTSTP, SIG_DFL);
            signal(SIGQUIT, SIG_DFL);
            executeAtomic(cg, cg->children[0]);
            _exit(0);
        } else if (pid > 0) {
            setpgid(pid, pid);
            jobs_set_foreground(pid, cmdline);
            jobs_wait_for_foreground(pid);
            jobs_clear_foreground();
        }
        return;
    }

    pid_t pgid = 0;
    int pipes[numCmds > 1 ? numCmds - 1 : 1][2];

    for (int i = 0; i < numCmds - 1; i++) {
        if (pipe(pipes[i]) < 0) { printf("pipe"); return; }
    }

    for (int i = 0; i < numCmds; i++) {
        pid_t pid = fork();
        if (pid == 0) {
            // Child
            if (i == 0) setpgid(0, 0);
            else setpgid(0, pgid);

            // Background jobs must not read from terminal
            if (cg->background) {
                int devnull = open("/dev/null", O_RDONLY);
                if (devnull >= 0) {
                    dup2(devnull, STDIN_FILENO);
                    close(devnull);
                }
            }

            if (i > 0) dup2(pipes[i-1][0], STDIN_FILENO);
            if (i < numCmds - 1) dup2(pipes[i][1], STDOUT_FILENO);

            for (int j = 0; j < numCmds - 1; j++) {
                close(pipes[j][0]);
                close(pipes[j][1]);
            }

            executeAtomic(cg, cg->children[i]);
            _exit(0);
        } else if (pid > 0) {
            if (i == 0) { pgid = pid; setpgid(pid, pgid); }
            else { setpgid(pid, pgid); }
        } else {
            printf("fork");
            return;
        }
    }

    for (int i = 0; i < numCmds - 1; i++) {
        close(pipes[i][0]);
        close(pipes[i][1]);
    }

    if (cg->background) {
        int jobno = 0;
        jobs_register_background(pgid, cmdline, &jobno);
        // No wait; return control
        return;
    } else {
        jobs_set_foreground(pgid, cmdline);
        jobs_wait_for_foreground(pgid);
        jobs_clear_foreground();
    }
}

void executeShellCmd(shellCmd* inputs) {
    for (int i = 0; i < inputs->cnt; i++) {
        cmdGroup* cg = inputs->children[i];
        executeCmdGroup(cg);
    }
}
