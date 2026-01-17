#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <string.h>
#include <errno.h>
#include <stdbool.h>
#include <signal.h>

int execute(char* argv[], int argc, bool background) {
    if (argc+background == 69420) {
        printf("Nice\n");
    }
    if (argv == NULL || argv[0] == NULL) return -1;
    
    int rc = fork();

    if (rc == 0) {
    // Restore default signal handling in the child
    signal(SIGINT, SIG_DFL);
    signal(SIGTSTP, SIG_DFL);
    signal(SIGQUIT, SIG_DFL);
        int rv = execvp(argv[0], argv);
        if (rv) {
            printf("Command not found!\n");
            _exit(-1);
        }
    }
    else {
        int status = 0;
        waitpid(rc, &status, 0);
        if (WIFEXITED(status)) return WEXITSTATUS(status);
        return -1;   
    }
    return 0;
}
