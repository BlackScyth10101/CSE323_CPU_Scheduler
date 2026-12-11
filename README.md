# CPU Scheduler Simulator

> CSE323 · Operating Systems Design · North South University

A complete **Operating Systems Design (CSE323)** project that simulates five classic CPU scheduling algorithms and, for the first time in this course's project space, runs them **live using real operating-system threads**.

## Short Introduction

The CPU scheduler is the heart of every operating system - it decides *which process runs next*. This project lets you see exactly what that means. It simulates **FCFS, SJF, SRTF, Priority and Round Robin** on any set of processes, draws a **Gantt chart** of the schedule, and computes waiting / turnaround / response times and CPU utilization for each algorithm.

The unique part: in **threaded mode**, every process is a real `pthread`. A dedicated scheduler thread dispatches them using **mutexes and condition variables** - the same synchronization primitives used inside actual operating systems - and you can *watch* processes get scheduled, preempted and completed in real time.

## Algorithms

| Algorithm | Preemptive | Policy |
|---|---|---|
| FCFS | No | First come, first served |
| SJF | No | Shortest job (burst) first |
| SRTF | Yes | Shortest remaining time first |
| Priority | Yes | Lower number = higher priority |
| Round Robin | Yes | Time quantum (configurable) |

## Features

- Gantt chart output with time axis
- Per-process Waiting / Turnaround / Response time
- Average waiting & turnaround, CPU utilization, makespan
- **Live threaded scheduling demo** (pthreads + mutex + condition variables)
- Load processes from `processes.txt` or enter manually
- Configurable Round Robin quantum

## How to Build & Run

```bash
gcc main.c -o scheduler -pthread -Wall
./scheduler
```

Sample `processes.txt` format: `id name arrival burst priority`

```
1 Process_A 0 8 2
2 Process_B 1 4 1
3 Process_C 2 9 3
4 Process_D 3 5 1
```

## Sample Output

```
================ ROUND ROBIN (q=4) ================

--- Gantt Chart ---
  P1    P2    P3    P4    P1    P3
  0 4  8  10  14  15  17  19  21  26

--- Statistics ---
PID    Arrival  Burst    Prio     Wait     Turn     Resp
1      0        8        2        6        14       0
2      1        4        1        9        13       4
3      2        9        3        5        15       4
4      3        5        1        9        16       8

Average Waiting Time    : 7.25
Average Turnaround Time : 14.50
```

## OS Concepts Demonstrated

- Process scheduling policies & preemption
- Threads (`pthread_create`, `pthread_join`)
- Mutual exclusion (`pthread_mutex_t`)
- Condition variables & the producer-consumer pattern
- The scheduler as a separate entity from running processes

## Tech Stack

- **C (C11)**
- **POSIX threads (pthreads)**
- Compiled with `gcc` (MSYS2/MinGW), also works on Linux/macOS

