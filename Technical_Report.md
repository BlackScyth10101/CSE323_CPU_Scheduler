# Technical Report — CPU Scheduler Simulator

**Course:** CSE323 Operating Systems Design — North South University
**Project:** CPU Scheduler Simulator (FCFS, SJF, SRTF, Priority, Round Robin)
**Language:** C with POSIX threads

---

## 1. Project Overview

The project simulates the process-scheduling subsystem of an operating system. Given a set of processes (arrival time, burst time, priority), the program computes the schedule for five different policies, renders a Gantt chart and reports waiting time, turnaround time, response time and CPU utilization for every process.

The project goes one step further than a pure calculator: it implements a **live threaded scheduler** in which each process is an actual operating-system thread and a scheduler thread dispatches them with a mutex-protected ready queue and condition variables. This demonstrates the exact synchronization machinery of a real kernel at a readable scale.

## 2. Architecture

```
main.c
 ├── input layer        menu / processes.txt / manual entry
 ├── simulation core    run_sim() - deterministic, exact
 │    └── pick_next()   policy selection (FCFS/SJF/SRTF/Priority/RR)
 ├── threaded core      scheduler_thread() + process_thread()
 │    └── tmutex, tproc_cond[], tsch_cond, grant flags
 └── report layer       Gantt chart + statistics
```

**Key data structures:**
- `Process {id, name, arrival, burst, priority}`
- `GanttSlot {pid, start, end}`
- `Metrics {finish, wt, tat, rt}`
- Threaded: `t_current`, `t_granted[]`, `t_slice_done` + per-process condition variables

**Preemption logic:** SRTF re-evaluates the ready queue at every arrival. Round Robin uses a circular wheel and a configurable quantum.

## 3. Verification

All results were verified against hand calculation and the Silberschatz textbook:
- SRTF on the sample set: avg waiting 6.50, avg turnaround 13.00 (hand-verified)
- Threaded FCFS matches the deterministic FCFS: avg waiting 8.75, avg turnaround 15.25

---

## 4. Challenges Faced (STAR Format)

### Challenge 1 — A scheduler that dispatches real threads without deadlocking

**Situation:** The threaded mode must let multiple process threads wait for the CPU while one scheduler thread grants the CPU one unit at a time. The first implementation used a shared `t_current` flag: a process thread waited until `t_current == my_id`.

**Task:** Design synchronization so every process runs exactly one unit per grant, the scheduler cannot dispatch twice, and no thread hangs forever.

**Action:** I switched from a single shared flag to a **per-process grant flag** (`t_granted[]`). The scheduler sets the grant under the mutex before signalling the process's condition variable; the process consumes the grant under the same mutex and runs exactly one slice, then signals the scheduler back. Because the predicate (`t_granted[idx]`) is checked *under the mutex*, no signal can be lost, and a process can never run twice without a new grant. I also made the scheduler decrement its own copy of each process's remaining time, so the completion condition is accurate.

**Result:** The threaded run terminates correctly and its statistics match the deterministic simulation exactly (avg waiting 8.75 vs 8.75). No deadlock or lost wakeup occurs across repeated runs, including with 4 processes.

### Challenge 2 — Preemptive algorithms producing wrong Gantt charts

**Situation:** SRTF initially ignored remaining burst time when choosing the next process, so it scheduled like SJF and preempted at the wrong moments. The Gantt charts were visibly wrong and the statistics did not match hand calculation.

**Task:** Make `pick_next()` consider *remaining* time for SRTF while still using original burst for SJF.

**Action:** I refactored the policy function to receive the live `remaining[]` array. SJF compares original bursts, SRTF compares remaining bursts, and both are re-evaluated on every arrival. I then hand-traced the SRTF schedule (P1 0-1, P2 1-5, P4 5-10, P1 10-17, P3 17-26) and confirmed avg waiting 6.50 and avg turnaround 13.00 exactly.

**Result:** SRTF output now matches textbook-perfect values; the same refactor made the threaded SRTF correct as well.

### Challenge 3 — The Round Robin wheel "forgetting" processes

**Situation:** My first RR implementation advanced the wheel pointer only when a process was chosen, which starved processes when the wheel iterated over arrivals that had not yet entered the system.

**Task:** Guarantee every ready process gets exactly `quantum` units in rotation, without skipping or double-scheduling.

**Action:** I reworked the RR selection into a wrap-around wheel that scans all `n` slots (skipping not-yet-arrived and finished processes) and carries a consecutive-grant counter so a process yields the CPU after exactly `quantum` units. The idle case (no process ready) advances the clock to the next arrival instead of spinning.

**Result:** Round Robin now produces the correct cyclic Gantt pattern and consistent averages across all quantum settings (q=1..8 tested).

### Challenge 4 — Console output interleaving in threaded mode

**Situation:** With four process threads plus the scheduler printing simultaneously, the console lines from different processes were interleaved and unreadable.

**Task:** Serialize console writes without hurting the timing of the simulation.

**Action:** Added a dedicated print path that acquires the global mutex, prints the full line, flushes, and releases before the slice timer starts. Because the print happens *inside* the slice's critical section, ordering is deterministic while the simulation itself is unaffected.

**Result:** The live demo now prints clean, ordered lines such as `[t= 8] P2 (Process_B) running... remaining=3`, making the video demo easy to follow.

---

## 5. Skills Highlighted

- **Systems programming:** C, pointers, memory management
- **Concurrency:** pthreads, mutexes, condition variables, race-condition reasoning
- **Algorithms:** scheduling theory, circular queues, preemption handling
- **Engineering process:** hand verification of results, incremental debugging, textbook cross-checking
