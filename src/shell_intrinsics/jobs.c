// Job control and builtins: activities, ping, fg, bg + Ctrl-C/Z/D handling
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <errno.h>
#include <termios.h>

#include "../../include/jobs.h"

typedef enum { JOB_RUNNING = 0, JOB_STOPPED = 1 } job_state_t;

typedef struct Job {
	int job_number;      // stable job id
	pid_t pgid;          // process group id representing the job
	char command[512];   // printable command
	job_state_t state;   // running or stopped
	int active;          // 1 if present, 0 if removed
	pid_t leader_pid;    // representative pid for printing
	int printed_completion; // ensure we print completion only once
	int abnormal_seen;      // saw any signaled child
} Job;

#define MAX_JOBS 128
static Job jobs[MAX_JOBS];
static int job_count = 0;
static int next_job_number = 1;

// Shell/terminal state
static pid_t shell_pgid = 0;
static int shell_terminal = -1;
static struct termios shell_tmodes;

// Foreground tracking
static volatile sig_atomic_t fg_active = 0;
static volatile sig_atomic_t fg_pgid = 0;
static char fg_command[512];

// --- Helpers ---
static void first_token(const char *src, char *dst, size_t dstsz) {
	if (!src || !*src) { if (dstsz) dst[0] = '\0'; return; }
	size_t i = 0;
	while (src[i] && src[i] != ' ' && src[i] != '\t' && src[i] != '|') {
		if (i + 1 < dstsz) dst[i] = src[i];
		i++;
	}
	if (dstsz) dst[i < dstsz ? i : dstsz-1] = '\0';
}
static int find_job_index_by_number(int num) {
	for (int i = 0; i < job_count; i++) {
		if (jobs[i].active && jobs[i].job_number == num) return i;
	}
	return -1;
}

static int find_job_index_by_pgid(pid_t pgid) {
	for (int i = 0; i < job_count; i++) {
		if (jobs[i].active && jobs[i].pgid == pgid) return i;
	}
	return -1;
}

static int add_or_get_job(pid_t pgid, const char *cmd, job_state_t state) {
	int idx = find_job_index_by_pgid(pgid);
	if (idx >= 0) {
		jobs[idx].state = state;
		if (cmd && cmd[0]) {
			strncpy(jobs[idx].command, cmd, sizeof(jobs[idx].command) - 1);
			jobs[idx].command[sizeof(jobs[idx].command) - 1] = '\0';
		}
		return jobs[idx].job_number;
	}
	if (job_count >= MAX_JOBS) return -1;
	int num = next_job_number++;
	jobs[job_count].job_number = num;
	jobs[job_count].pgid = pgid;
	jobs[job_count].state = state;
	jobs[job_count].active = 1;
	jobs[job_count].leader_pid = pgid;
	jobs[job_count].printed_completion = 0;
	jobs[job_count].abnormal_seen = 0;
	if (cmd && cmd[0]) {
		strncpy(jobs[job_count].command, cmd, sizeof(jobs[job_count].command) - 1);
		jobs[job_count].command[sizeof(jobs[job_count].command) - 1] = '\0';
	} else {
		strcpy(jobs[job_count].command, "");
	}
	job_count++;
	return num;
}

static void remove_job_index(int idx) {
	if (idx < 0 || idx >= job_count) return;
	jobs[idx].active = 0;
}

static void refresh_jobs_states() {
	// Remove jobs whose process group no longer exists; update STOPPED/RUNNING when possible
	for (int i = 0; i < job_count; i++) {
		if (!jobs[i].active) continue;
		if (kill(-jobs[i].pgid, 0) == -1 && errno == ESRCH) {
			// No such process group anymore
			jobs[i].active = 0;
			continue;
		}
		// Try to detect if continued (WCONTINUED) or stopped (WUNTRACED)
		int status;
		pid_t w = waitpid(-jobs[i].pgid, &status, WNOHANG | WUNTRACED | WCONTINUED);
		if (w > 0) {
			if (WIFSTOPPED(status)) jobs[i].state = JOB_STOPPED;
			else if (WIFCONTINUED(status)) jobs[i].state = JOB_RUNNING;
			else if (WIFEXITED(status) || WIFSIGNALED(status)) {
				// Might be just one child; group may still exist; re-check existence
				if (kill(-jobs[i].pgid, 0) == -1 && errno == ESRCH) jobs[i].active = 0;
			}
		}
	}
}

// --- Signal Handlers ---
static void sigint_handler(int sig) {
	(void)sig;
	if (fg_active && fg_pgid > 0) {
		// Forward to the foreground process group
		kill(-fg_pgid, SIGINT);
	}
}

// We ignore SIGTSTP in the shell; the kernel sends it to the foreground job group
// static void sigtstp_handler(int sig) { (void)sig; }

// --- Public API ---
void jobs_init() {
	shell_terminal = STDIN_FILENO;
	shell_pgid = getpid();
	// Put shell in its own process group
	setpgid(shell_pgid, shell_pgid);
	tcsetpgrp(shell_terminal, shell_pgid);
	tcgetattr(shell_terminal, &shell_tmodes);

	struct sigaction sa_int = {0};
	sa_int.sa_handler = sigint_handler;
	sigemptyset(&sa_int.sa_mask);
	sa_int.sa_flags = SA_RESTART;
	sigaction(SIGINT, &sa_int, NULL);

	// Shell should not stop on Ctrl-Z; ignore SIGTSTP
	signal(SIGTSTP, SIG_IGN);

	// Avoid shell being stopped by background I/O
	signal(SIGTTOU, SIG_IGN);
	signal(SIGTTIN, SIG_IGN);
	signal(SIGQUIT, SIG_IGN);
}

void jobs_handle_eof() {
	// Ctrl-D: print logout, kill all child jobs, and exit(0)
	printf("logout\n");
	fflush(stdout);

	// Kill foreground if any
	if (fg_active && fg_pgid > 0) {
		kill(-fg_pgid, SIGKILL);
	}
	// Kill all background/stopped groups
	for (int i = 0; i < job_count; i++) {
		if (!jobs[i].active) continue;
		kill(-jobs[i].pgid, SIGKILL);
	}
	// Best effort: reap
	while (waitpid(-1, NULL, WNOHANG) > 0) {}
	exit(0);
}

void jobs_set_foreground(pid_t pgid, const char *cmdline) {
	fg_active = 1;
	fg_pgid = pgid;
	if (cmdline) {
		strncpy(fg_command, cmdline, sizeof(fg_command) - 1);
		fg_command[sizeof(fg_command) - 1] = '\0';
	} else {
		fg_command[0] = '\0';
	}
	// Give terminal to this job
	tcsetpgrp(shell_terminal, pgid);
}

void jobs_clear_foreground() {
	// Return terminal to shell
	tcsetpgrp(shell_terminal, shell_pgid);
	fg_active = 0;
	fg_pgid = 0;
	fg_command[0] = '\0';
}

void jobs_register_background(pid_t pgid, const char *cmdline, int *out_job_number) {
	int num = add_or_get_job(pgid, cmdline, JOB_RUNNING);
	// Print per D.2 when launching background: [job_number] process_id
	if (num >= 0) {
		int idx = find_job_index_by_pgid(pgid);
		if (idx >= 0) {
			// Use pgid as representative pid (leader)
			jobs[idx].leader_pid = pgid;
			printf("[%d] %d\n", num, (int)pgid);
			fflush(stdout);
		}
	}
	if (out_job_number) *out_job_number = num;
}

void jobs_wait_for_foreground(pid_t pgid) {
	int status;
	// Wait for any child in the group
	while (1) {
		pid_t w = waitpid(-pgid, &status, WUNTRACED);
		if (w == -1) {
			if (errno == EINTR) continue;
			break;
		}
		if (WIFSTOPPED(status)) {
			// Ensure job exists and print required message
			int num = add_or_get_job(pgid, fg_command, JOB_STOPPED);
			char name[256];
			first_token(fg_command, name, sizeof(name));
			if (num >= 0) {
				printf("[%d] Stopped %s\n", num, name);
				fflush(stdout);
			}
			break;
		}
		if (WIFEXITED(status) || WIFSIGNALED(status)) {
			// Process may still have siblings; check if group remains
			if (kill(-pgid, 0) == -1 && errno == ESRCH) {
				// Remove job if present
				int idx = find_job_index_by_pgid(pgid);
				if (idx >= 0) remove_job_index(idx);
				break;
			}
			// otherwise continue waiting for remaining
		}
	}
}

void jobs_poll_background() {
	// Check for any status changes of background jobs and print messages
	for (int i = 0; i < job_count; i++) {
		if (!jobs[i].active) continue;
		int status;
		pid_t w;
		// Use -pgid to reap one by one with WNOHANG
		while ((w = waitpid(-jobs[i].pgid, &status, WNOHANG | WUNTRACED | WCONTINUED)) > 0) {
			if (WIFEXITED(status) || WIFSIGNALED(status)) {
				if (WIFSIGNALED(status)) jobs[i].abnormal_seen = 1;
			} else if (WIFSTOPPED(status)) {
				jobs[i].state = JOB_STOPPED;
			} else if (WIFCONTINUED(status)) {
				jobs[i].state = JOB_RUNNING;
			}
		}
		// If group is gone and we haven't printed completion yet, do it now
		if (!jobs[i].printed_completion && ( (w == -1 && errno == ECHILD) || (kill(-jobs[i].pgid, 0) == -1 && errno == ESRCH) )) {
			char name[256];
			first_token(jobs[i].command, name, sizeof(name));
			if (jobs[i].abnormal_seen) {
				printf("%s with pid %d exited abnormally\n", name, (int)jobs[i].leader_pid);
			} else {
				printf("%s with pid %d exited normally\n", name, (int)jobs[i].leader_pid);
			}
			fflush(stdout);
			jobs[i].printed_completion = 1;
			jobs[i].active = 0;
		}
	}
}

// --- Builtins ---
static int cmp_jobs_by_cmd(const void *a, const void *b) {
	const Job *ja = *(const Job * const *)a;
	const Job *jb = *(const Job * const *)b;
	char aa[256], bb[256];
	first_token(ja->command, aa, sizeof(aa));
	first_token(jb->command, bb, sizeof(bb));
	return strcmp(aa, bb);
}

void builtin_activities() {
	refresh_jobs_states();
	// Build list
	Job *arr[MAX_JOBS];
	int n = 0;
	for (int i = 0; i < job_count; i++) {
		if (jobs[i].active) arr[n++] = &jobs[i];
	}
	// Sort lexicographically by command name
	qsort(arr, n, sizeof(Job *), cmp_jobs_by_cmd);
	// Print and prune dead
	for (int i = 0; i < n; i++) {
		Job *j = arr[i];
		if (!j->active) continue;
		const char *state = (j->state == JOB_RUNNING) ? "Running" : "Stopped";
		char name[256];
		first_token(j->command, name, sizeof(name));
		printf("[%d] : %s - %s\n", (int)j->pgid, name, state);
	}
}

static int parse_int(const char *s, long *out) {
	if (!s || !*s) return 0;
	char *end = NULL;
	errno = 0;
	long v = strtol(s, &end, 10);
	if (errno != 0 || end == s || *end != '\0') return 0;
	*out = v;
	return 1;
}

void builtin_ping(char **argv, int argc) {
	// argv: ["ping", pid, signal]
	if (argc < 3 || argv[1] == NULL || argv[2] == NULL) { printf("Invalid syntax!\n"); return; }
	long pid_l = 0, sig_l = 0;
	if (!parse_int(argv[1], &pid_l) || !parse_int(argv[2], &sig_l)) {
		printf("Invalid syntax!\n");
		return;
	}
	pid_t pid = (pid_t)pid_l;
	int input_signal = (int)sig_l;
	int actual_signal = input_signal % 32;
	if (kill(pid, 0) == -1 && errno == ESRCH) {
		printf("No such process found\n");
		return;
	}
	if (kill(pid, actual_signal) == -1) {
		if (errno == ESRCH) printf("No such process found\n");
		// For other errors, keep silent per spec
		return;
	}
	printf("Sent signal %d to process with pid %d\n", input_signal, (int)pid);
}

static int most_recent_job_index() {
	// Pick the highest job_number among active
	int idx = -1;
	int best = -1;
	for (int i = 0; i < job_count; i++) {
		if (jobs[i].active && jobs[i].job_number > best) {
			best = jobs[i].job_number;
			idx = i;
		}
	}
	return idx;
}

void builtin_fg(char **argv, int argc) {
    (void) argc;
	// argc includes the trailing NULL from parsing; compute effective
	int eargc = 0; while (argv[eargc] != NULL) eargc++;
	refresh_jobs_states();
	int idx = -1;
	if (eargc == 1) {
		idx = most_recent_job_index();
	} else if (eargc == 2) {
		long num;
		if (!parse_int(argv[1], &num)) { printf("No such job\n"); return; }
		idx = find_job_index_by_number((int)num);
	} else {
		printf("No such job\n");
		return;
	}
	if (idx < 0 || !jobs[idx].active) { printf("No such job\n"); return; }

	Job *j = &jobs[idx];
	// Print entire command when bringing to foreground
	if (j->command[0]) printf("%s\n", j->command);

	// Continue if stopped
	if (j->state == JOB_STOPPED) kill(-j->pgid, SIGCONT);
	// Mark running and keep in job list
	j->state = JOB_RUNNING;

	jobs_set_foreground(j->pgid, j->command);
	jobs_wait_for_foreground(j->pgid);
	jobs_clear_foreground();
}

void builtin_bg(char **argv, int argc) {
    (void) argc;
	int eargc = 0; while (argv[eargc] != NULL) eargc++;
	refresh_jobs_states();
	int idx = -1;
	if (eargc == 1) {
		idx = most_recent_job_index();
	} else if (eargc == 2) {
		long num;
		if (!parse_int(argv[1], &num)) { printf("No such job\n"); return; }
		idx = find_job_index_by_number((int)num);
	} else {
		printf("No such job\n");
		return;
	}
	if (idx < 0 || !jobs[idx].active) { printf("No such job\n"); return; }

	Job *j = &jobs[idx];
	if (j->state == JOB_RUNNING) {
		printf("Job already running\n");
		return;
	}
	// Resume in background
	if (kill(-j->pgid, SIGCONT) == 0) {
		j->state = JOB_RUNNING;
		char name[256];
		first_token(j->command, name, sizeof(name));
		printf("[%d] %s &\n", j->job_number, name);
	}
}

