#ifndef JOBS_H
#define JOBS_H

#include <sys/types.h>

void jobs_init();

void jobs_handle_eof();

void builtin_activities();
void builtin_ping(char **argv, int argc);
void builtin_fg(char **argv, int argc);
void builtin_bg(char **argv, int argc);

void jobs_set_foreground(pid_t pgid, const char *cmdline);
void jobs_clear_foreground();
void jobs_register_background(pid_t pgid, const char *cmdline, int *out_job_number);

void jobs_wait_for_foreground(pid_t pgid);

void jobs_poll_background();

#endif 
