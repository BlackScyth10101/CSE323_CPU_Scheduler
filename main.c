/*
 * =====================================================================
 *  CPU SCHEDULER SIMULATOR  -  CSE323 Operating Systems Design
 *  -------------------------------------------------------------------
 *  Simulates 5 CPU scheduling algorithms with full Gantt charts and
 *  statistics. A threaded mode runs every process as a real pthread,
 *  scheduled live by a scheduler thread using mutex + condition
 *  variables (true OS-style synchronization).
 *
 *  Algorithms:
 *    1. FCFS      - First Come First Served (non-preemptive)
 *    2. SJF       - Shortest Job First      (non-preemptive)
 *    3. SRTF      - Shortest Remaining Time First (preemptive)
 *    4. Priority  - preemptive, lower number = higher priority
 *    5. Round Robin - preemptive, configurable time quantum
 *
 *  Build:  gcc main.c -o scheduler -pthread -Wall
 *  Run:    ./scheduler
 * =====================================================================
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <time.h>

#define MAX_PROC   32
#define MAX_NAME   32

typedef struct {
    int   id;
    char  name[MAX_NAME];
    int   arrival;
    int   burst;
    int   priority;
} Process;

typedef struct {
    int  pid;
    int  start;
    int  end;
} GanttSlot;

typedef struct {
    int  pid;
    int  finish;
    int  wt;
    int  tat;
    int  rt;          /* response time (first time on CPU - arrival) */
} Metrics;

/* ---------------- globals (single simulation at a time) ---------------- */
static Process     procs[MAX_PROC];
static int         nprocs = 0;
static int         time_quantum = 4;

static GanttSlot   gantt[MAX_PROC * 200];
static int         ngantt = 0;

static Metrics     met[MAX_PROC];

/* ---------------- threaded simulation globals ---------------- */
static pthread_t        scheduler_tid;
static pthread_mutex_t  tmutex;
static pthread_cond_t   tproc_cond[MAX_PROC];   /* signalled when it is a process's turn */
static pthread_cond_t   tsch_cond;              /* scheduler waits for slice completion */
static int              t_current = -1;         /* process currently on CPU */
static int              t_granted[MAX_PROC];    /* CPU grant pending for a process */
static int              t_slice_done = 0;
static int              t_stop = 0;
static int              t_mode;                 /* chosen policy id */
static int              t_time = 0;
static int              t_sleep_us;             /* real time per simulated unit */
static int              t_remaining[MAX_PROC];
static int              t_rt[MAX_PROC];
static int              t_first_start[MAX_PROC];
static int              t_finish[MAX_PROC];
static int              t_quantum = 4;

/* ===================== helper: input ===================== */

static void add_process(int id, const char *name, int arrival, int burst, int priority)
{
    if (nprocs >= MAX_PROC) return;
    procs[nprocs].id = id;
    snprintf(procs[nprocs].name, MAX_NAME, "%s", name);
    procs[nprocs].arrival = arrival;
    procs[nprocs].burst = burst;
    procs[nprocs].priority = priority;
    nprocs++;
}

static int read_processes_from_file(const char *fname)
{
    FILE *f = fopen(fname, "r");
    if (!f) return -1;
    nprocs = 0;
    int id, arr, bur, pri;
    char name[MAX_NAME];
    while (nprocs < MAX_PROC &&
           fscanf(f, "%d %s %d %d %d", &id, name, &arr, &bur, &pri) == 5) {
        add_process(id, name, arr, bur, pri);
    }
    fclose(f);
    return nprocs;
}

static void manual_input(void)
{
    printf("\n-- Enter processes --\n");
    printf("Format per line: id name arrival_time burst_time priority\n");
    printf("Type 'done' when finished.\n\n");
    char line[128];
    while (nprocs < MAX_PROC) {
        printf("  P%d> ", nprocs);
        if (!fgets(line, sizeof line, stdin)) break;
        if (strncmp(line, "done", 4) == 0) break;
        int id, arr, bur, pri;
        char name[MAX_NAME];
        if (sscanf(line, "%d %s %d %d %d", &id, name, &arr, &bur, &pri) == 5)
            add_process(id, name, arr, bur, pri);
        else
            printf("  (bad format, ignored)\n");
    }
}

/* ===================== pure simulation ===================== */

static void reset_sim(void)
{
    ngantt = 0;
    memset(met, 0, sizeof met);
}

/* policy: returns pid to run next at time t, or -1 if none ready.
 * mode: 1 FCFS, 2 SJF, 3 SRTF, 4 Priority, 5 Round Robin */
static int pick_next(int mode, int t, const int remaining[MAX_PROC])
{
    int best = -1;
    for (int i = 0; i < nprocs; i++) {
        if (procs[i].arrival > t) continue;
        if (remaining[i] <= 0) continue;          /* already finished */
        if (best == -1) { best = i; continue; }

        switch (mode) {
        case 1: /* FCFS: earliest arrival, then lowest id */
            if (procs[i].arrival < procs[best].arrival) best = i;
            break;
        case 2: /* SJF: smallest burst */
            if (procs[i].burst < procs[best].burst) best = i;
            break;
        case 3: /* SRTF: smallest remaining */
            if (remaining[i] < remaining[best]) best = i;
            break;
        case 4: /* Priority: lower number = higher priority */
            if (procs[i].priority < procs[best].priority) best = i;
            break;
        case 5: /* RR: handled in run_sim wheel */
            break;
        }
    }
    return best;
}

static void run_sim(int mode, const char *mode_name)
{
    reset_sim();
    int t = 0;
    int remaining[MAX_PROC];
    for (int i = 0; i < nprocs; i++) {
        remaining[i] = procs[i].burst;
        met[i].pid = procs[i].id;
        met[i].rt = -1;
    }

    int rr_idx = 0;              /* round robin wheel position */

    while (1) {
        /* find next ready */
        int next = -1;

        if (mode == 5) {         /* round robin: look ahead for arrivals */
            /* walk the wheel starting from rr_idx, only among arrived procs */
            for (int step = 0; step < nprocs; step++) {
                int i = (rr_idx + step) % nprocs;
                if (procs[i].arrival <= t && remaining[i] > 0) {
                    next = i;
                    rr_idx = (i + 1) % nprocs;
                    break;
                }
            }
        } else {
            next = pick_next(mode, t, remaining);
        }

        if (next == -1) {        /* CPU idle */
            /* advance to next arrival */
            int soonest = -1;
            for (int i = 0; i < nprocs; i++)
                if (procs[i].arrival > t && remaining[i] > 0 &&
                    (soonest == -1 || procs[i].arrival < soonest))
                    soonest = procs[i].arrival;
            if (soonest == -1) break;
            t = soonest;
            continue;
        }

        /* decide how long this run lasts */
        int run;
        if (mode == 5) run = (time_quantum < remaining[next]) ? time_quantum : remaining[next];
        else if (mode == 3) { /* preemptive: run until next arrival or finish */
            int lim = remaining[next];
            for (int i = 0; i < nprocs; i++)
                if (remaining[i] > 0 && procs[i].arrival > t &&
                    procs[i].arrival < t + lim)
                    lim = procs[i].arrival - t;
            run = lim;
        } else run = remaining[next];  /* non-preemptive */

        /* record start of gantt slot */
        if (ngantt == 0 || gantt[ngantt - 1].pid != procs[next].id) {
            gantt[ngantt].pid = procs[next].id;
            gantt[ngantt].start = t;
            ngantt++;
        }
        /* response time */
        if (met[next].rt == -1) met[next].rt = t - procs[next].arrival;

        /* run */
        t += run;
        remaining[next] -= run;
        gantt[ngantt - 1].end = t;

        if (remaining[next] == 0) {
            met[next].finish = t;
            met[next].tat = t - procs[next].arrival;
            met[next].wt = met[next].tat - procs[next].burst;
        }
    }

    /* ---- output ---- */
    int total_tat = 0, total_wt = 0, total_burst = 0;
    for (int i = 0; i < nprocs; i++) {
        total_tat += met[i].tat;
        total_wt += met[i].wt;
        total_burst += procs[i].burst;
    }

    printf("\n\n================ %s ================\n", mode_name);
    printf("\n--- Gantt Chart ---\n");
    printf("  ");
    for (int i = 0; i < ngantt; i++) {
        int w = gantt[i].end - gantt[i].start;
        char lbl[16];
        snprintf(lbl, sizeof lbl, "P%d", procs[gantt[i].pid].id);
        int pad = (w > (int)strlen(lbl)) ? w - (int)strlen(lbl) : 1;
        printf(" %s", lbl);
        for (int p = 0; p < pad; p++) printf(" ");
    }
    printf("\n  ");
    for (int i = 0; i < ngantt; i++) {
        int w = gantt[i].end - gantt[i].start;
        printf(" %d", gantt[i].start);
        for (int p = 0; p < (w > 2 ? w - 2 : 1); p++) printf(" ");
    }
    if (ngantt) printf(" %d\n", gantt[ngantt - 1].end);

    printf("\n--- Statistics ---\n");
    printf("%-6s %-8s %-8s %-8s %-8s %-8s %-8s\n",
           "PID", "Arrival", "Burst", "Prio", "Wait", "Turn", "Resp");
    for (int i = 0; i < nprocs; i++) {
        printf("%-6d %-8d %-8d %-8d %-8d %-8d %-8d\n",
               procs[i].id, procs[i].arrival, procs[i].burst, procs[i].priority,
               met[i].wt, met[i].tat, met[i].rt);
    }
    printf("\nAverage Waiting Time    : %.2f\n", (double)total_wt / nprocs);
    printf("Average Turnaround Time : %.2f\n", (double)total_tat / nprocs);
    printf("CPU utilization         : %.1f%%\n",
           t == 0 ? 0.0 : 100.0 * (double)total_burst / (double)t);
    printf("Makespan (completion)   : %d units\n", t);
}

/* ===================== threaded simulation ===================== */

static void *process_thread(void *arg)
{
    int idx = *(int *)arg;
    free(arg);
    while (1) {
        pthread_mutex_lock(&tmutex);
        while (!t_stop && !t_granted[idx])
            pthread_cond_wait(&tproc_cond[idx], &tmutex);
        if (t_stop) { pthread_mutex_unlock(&tmutex); break; }

        /* our slice: 1 time unit */
        t_granted[idx] = 0;
        if (t_first_start[idx] == -1) {
            t_first_start[idx] = t_time;
            t_rt[idx] = t_time - procs[idx].arrival;
        }
        t_remaining[idx]--;
        /* record finish */
        if (t_remaining[idx] == 0) t_finish[idx] = t_time + 1;

        printf("    [t=%2d] P%-2d (%-10s) running... remaining=%d\n",
               t_time, procs[idx].id, procs[idx].name, t_remaining[idx]);
        usleep(t_sleep_us);

        t_slice_done = 1;
        pthread_cond_signal(&tsch_cond);
        pthread_mutex_unlock(&tmutex);
    }
    return NULL;
}

static void *scheduler_thread(void *arg)
{
    (void)arg;
    int remaining[MAX_PROC];
    int rr_idx = 0;
    int grants_cur = 0;          /* consecutive grants to current proc (RR quantum) */
    int cur = -1;
    for (int i = 0; i < nprocs; i++) {
        remaining[i] = procs[i].burst;
        t_remaining[i] = procs[i].burst;
        t_first_start[i] = -1;
        t_finish[i] = -1;
        t_rt[i] = -1;
    }

    while (1) {
        pthread_mutex_lock(&tmutex);
        if (t_stop) { pthread_mutex_unlock(&tmutex); break; }

        /* pick next process per policy */
        int next = -1;
        if (t_mode == 5) {
            /* round robin wheel; skip finished procs */
            int started = 0;
            while (started < nprocs) {
                int i = rr_idx;
                rr_idx = (rr_idx + 1) % nprocs;
                started++;
                if (procs[i].arrival > t_time || remaining[i] <= 0) continue;
                /* after the quantum, move to a different ready process */
                if (cur != -1 && i == cur && grants_cur >= t_quantum) continue;
                next = i;
                break;
            }
        } else {
            for (int i = 0; i < nprocs; i++) {
                if (procs[i].arrival > t_time || remaining[i] <= 0) continue;
                if (next == -1) { next = i; continue; }
                int take = 0;
                switch (t_mode) {
                case 1: take = procs[i].arrival < procs[next].arrival; break;
                case 2: take = procs[i].burst < procs[next].burst; break;
                case 3: take = remaining[i] < remaining[next]; break;
                case 4: take = procs[i].priority < procs[next].priority; break;
                }
                if (take) next = i;
            }
        }

        if (next == -1) {           /* idle: advance time to next arrival */
            int soonest = -1;
            for (int i = 0; i < nprocs; i++)
                if (procs[i].arrival > t_time && remaining[i] > 0 &&
                    (soonest == -1 || procs[i].arrival < soonest))
                    soonest = procs[i].arrival;
            if (soonest == -1) t_stop = 1;
            else t_time = soonest;
            pthread_mutex_unlock(&tmutex);
            if (t_stop) break;
            continue;
        }

        /* dispatch: grant the CPU to `next` */
        if (next == cur) grants_cur++;
        else { grants_cur = 1; cur = next; }
        t_current = next;
        t_slice_done = 0;
        t_granted[next] = 1;
        pthread_cond_signal(&tproc_cond[next]);

        /* wait for the slice to finish */
        while (!t_slice_done && !t_stop)
            pthread_cond_wait(&tsch_cond, &tmutex);

        t_time++;
        remaining[next]--;
        t_current = -1;

        if (remaining[next] == 0) {     /* quantum resets when proc changes */
            cur = -1;
            grants_cur = 0;
        }

        int done = 1;
        for (int i = 0; i < nprocs; i++)
            if (remaining[i] > 0) { done = 0; break; }
        if (done) t_stop = 1;

        pthread_mutex_unlock(&tmutex);
    }

    /* broadcast stop so all process threads exit */
    pthread_mutex_lock(&tmutex);
    t_stop = 1;
    for (int i = 0; i < nprocs; i++) pthread_cond_broadcast(&tproc_cond[i]);
    pthread_mutex_unlock(&tmutex);
    return NULL;
}

static void run_threaded(int mode, const char *mode_name, int sleep_us)
{
    printf("\n\n================ THREADED: %s ================\n", mode_name);
    printf("(every process is a real pthread; a scheduler thread dispatches them\n");
    printf(" using mutex + condition variables. 1 simulated unit = %d ms)\n\n",
           sleep_us / 1000);

    pthread_mutex_init(&tmutex, NULL);
    pthread_cond_init(&tsch_cond, NULL);
    for (int i = 0; i < nprocs; i++) pthread_cond_init(&tproc_cond[i], NULL);

    t_mode = mode;
    t_time = 0;
    t_stop = 0;
    t_sleep_us = sleep_us;
    t_quantum = time_quantum;

    pthread_t ptids[MAX_PROC];
    for (int i = 0; i < nprocs; i++) {
        int *idx = malloc(sizeof(int));
        *idx = i;
        pthread_create(&ptids[i], NULL, process_thread, idx);
    }
    pthread_create(&scheduler_tid, NULL, scheduler_thread, NULL);

    pthread_join(scheduler_tid, NULL);
    for (int i = 0; i < nprocs; i++) pthread_join(ptids[i], NULL);

    /* report */
    int total_wt = 0, total_tat = 0;
    printf("\n--- Threaded run statistics ---\n");
    printf("%-6s %-8s %-8s %-8s\n", "PID", "Finish", "Wait", "Turn");
    for (int i = 0; i < nprocs; i++) {
        int tat = t_finish[i] - procs[i].arrival;
        int wt = tat - procs[i].burst;
        total_wt += wt; total_tat += tat;
        printf("%-6d %-8d %-8d %-8d\n", procs[i].id, t_finish[i], wt, tat);
    }
    printf("Average Waiting: %.2f   Average Turnaround: %.2f\n",
           (double)total_wt / nprocs, (double)total_tat / nprocs);

    pthread_mutex_destroy(&tmutex);
    pthread_cond_destroy(&tsch_cond);
    for (int i = 0; i < nprocs; i++) pthread_cond_destroy(&tproc_cond[i]);
}

/* ===================== main ===================== */

static void print_menu(void)
{
    printf("\n==============================================\n");
    printf("  CPU SCHEDULER SIMULATOR  (CSE323 Project)\n");
    printf("==============================================\n");
    printf("  Loaded processes: %d\n", nprocs);
    printf("  Time quantum (RR): %d\n", time_quantum);
    printf("\n  1. FCFS      - First Come First Served\n");
    printf("  2. SJF       - Shortest Job First\n");
    printf("  3. SRTF      - Shortest Remaining Time First\n");
    printf("  4. Priority  - Preemptive priority\n");
    printf("  5. Round Robin\n");
    printf("  6. Threaded demo (run a policy live with pthreads)\n");
    printf("  7. Change time quantum\n");
    printf("  8. Load processes from file (processes.txt)\n");
    printf("  9. Enter processes manually\n");
    printf("  0. Exit\n");
    printf("  Choose: ");
}

int main(void)
{
    /* sensible default sample set */
    add_process(1, "Process_A", 0, 8, 2);
    add_process(2, "Process_B", 1, 4, 1);
    add_process(3, "Process_C", 2, 9, 3);
    add_process(4, "Process_D", 3, 5, 1);

    char cmd[16];
    while (1) {
        print_menu();
        if (!fgets(cmd, sizeof cmd, stdin)) break;
        int c = atoi(cmd);
        switch (c) {
        case 1: run_sim(1, "FCFS"); break;
        case 2: run_sim(2, "SJF"); break;
        case 3: run_sim(3, "SRTF"); break;
        case 4: run_sim(4, "PRIORITY"); break;
        case 5: {
            char buf[48];
            snprintf(buf, sizeof buf, "ROUND ROBIN (q=%d)", time_quantum);
            run_sim(5, buf);
            break;
        }
        case 6:
            printf("\nWhich policy? (1-FCFS 2-SJF 3-SRTF 4-Priority 5-RR): ");
            if (!fgets(cmd, sizeof cmd, stdin)) break;
            run_threaded(atoi(cmd), "LIVE THREADS", 300000);
            break;
        case 7:
            printf("New quantum: ");
            if (fgets(cmd, sizeof cmd, stdin)) time_quantum = atoi(cmd);
            break;
        case 8: {
            int n = read_processes_from_file("processes.txt");
            if (n > 0) printf("Loaded %d processes from processes.txt\n", n);
            else printf("Could not read processes.txt (format: id name arrival burst priority)\n");
            break;
        }
        case 9: manual_input(); break;
        case 0: return 0;
        default: break;
        }
    }
    return 0;
}
