// #include "parsing.h"
#include "shell_input.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pwd.h>
#include <unistd.h>
#include <sys/utsname.h>
#include "../../include/jobs.h"

char* getUname() {
    char* user = (char*) malloc(sizeof(char)*256);
    
    struct passwd* pw = getpwuid(getuid());
    strcpy(user, pw->pw_name);

    return user;
}

char* getSysname() {
    char* sysname = (char*) malloc(sizeof(char)*256);

    struct utsname uts;
    uname(&uts);
    strcpy(sysname, uts.nodename);

    return sysname;
}

char* getPwd(char launchDir[]) {
    char* cwd = (char*) malloc(sizeof(char)*256);
    
    getcwd(cwd, sizeof(char)*256);
    
    if (strlen(launchDir) > strlen(cwd)) {
        return cwd;
    }

    if (strlen(launchDir) == strlen(cwd)) {
        return "~";
    }

    int inHome = 1, i=0;

    for (;i<(int) strlen(launchDir);i++) {
        if (launchDir[i] != cwd[i]) {
            inHome = 0;
            break;
        }
    }

    if (!inHome) {
        return cwd;
    }

    char* pwd = (char*) malloc(sizeof(char)*256);

    pwd[0] = '~';
    pwd[1] = '/';

    for (int j=i;j<(int) strlen(cwd);j++) {
        pwd[j-i+1] = cwd[j];
    }

    pwd[(int) strlen(cwd)-i+1] = '\0';
    
    // printf("%s\n%s", cwd, pwd);
    
    free(cwd);

    return pwd;
}

void showPrompt(char launchDir[]) {
    char* user = getUname();
    char* sysname = getSysname();
    char* pwd = getPwd(launchDir);

    printf("<%s@%s:%s> ", user, sysname, pwd);
}


shellCmd* getInput() {
    char* line = (char*) malloc(sizeof(char)*4096);
    size_t len = 0;
    
    if (getline(&line, &len, stdin) == -1) {
        // EOF (Ctrl-D)
        jobs_handle_eof();
        return NULL; // unreachable
    }

    line = sanitize(line);
    addLog(line);
    // After user input but before parsing, poll background jobs
    jobs_poll_background();

    shellCmd* cmd = (shellCmd*) malloc(sizeof(shellCmd));

    // If the line is effectively empty (just a delimiter), do nothing
    if (line[0] == '\0' || (line[0] == ';' && line[1] == '\0')) {
        cmd->cnt = 0;
        cmd->children = NULL;
        return cmd;
    }

    if (!checkShellCmd(line, cmd)) {
        return NULL;
    }

    return cmd;
}   
