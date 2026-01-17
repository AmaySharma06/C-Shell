#include <stdbool.h>
#include <wait.h>
#include "hop.h"
#include "arbitrary.h"
#include "reveal.h"
#include "log.h"

typedef struct atomic { 
    char** children;    
    int cnt;
} atomic;

typedef struct cmdGroup {
    atomic** children;
    int cnt;
    bool background;
} cmdGroup;

typedef struct shellCmd {
    cmdGroup** children;
    int cnt;
} shellCmd;

char* sanitize(char* string);
bool checkShellCmd(char* string, shellCmd* obj);
void executeShellCmd(shellCmd* inputs);
void checkBackgroundJobs();