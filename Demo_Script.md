# Demo Video Script — CPU Scheduler Simulator (2-3 minutes)

**Tip:** record with OBS/phone, screen area focused on the terminal. Keep the font large enough to read on a phone.

---

## [0:00-0:20] Introduction (20s)

> "This is my CSE323 Operating Systems Design project: a **CPU Scheduler Simulator** written in C. It simulates the five classic CPU scheduling algorithms — FCFS, SJF, SRTF, Priority and Round Robin — complete with Gantt charts and statistics. And it does something extra: it runs the schedule *live*, where every process is a real thread and a scheduler thread dispatches them using mutexes and condition variables — the same synchronization primitives a real kernel uses."

*(show the main menu)*

## [0:20-0:50] Deterministic simulation (30s)

> "Here I run Round Robin with a quantum of 4 on four sample processes. The program prints the Gantt chart — you can see P1 and P3 alternating as they would on a real system — and then the full statistics table: waiting time, turnaround time and response time for each process, with averages at the bottom."

*(type 5 → show Gantt + stats → type 3)*

> "Now the preemptive SRTF algorithm. Notice the average waiting time drops from 7.25 to 6.50 — the scheduler is always jumping to the process with the shortest *remaining* time."

## [0:50-1:40] The threaded live demo (50s)

> "And now the part I'm most proud of. I select the threaded demo and run FCFS. Every process here is a real operating-system thread. The scheduler thread is granting the CPU, one time unit at a time, using a mutex-protected ready queue and condition variables. Watch the timestamps — P1 runs, then P2, P3, P4, each blocking on a condition variable until the scheduler wakes it."

*(type 6, then 1 — let it run ~10 seconds, let the log lines scroll)*

> "You can see `[t= 8] P2 running, remaining=3` — that's a real thread, woken by the scheduler, doing a real slice of work, then going back to sleep."

## [1:40-2:10] File input + flexibility (30s)

> "The simulator also reads any process set from a file — here's a 6-process example — so you can analyze any workload, not just the sample. And the Round Robin quantum is configurable, which lets you study the effect of the quantum on fairness versus overhead."

*(load processes.txt, run SJF briefly)*

## [2:10-2:40] Challenges + close (30s)

> "The hardest challenge was making the threaded scheduler safe: my first version had a lost-wakeup race that could double-schedule a process. I fixed it with per-process grant flags checked under the mutex — that's covered in the STAR section of my technical report. The final verification: threaded results match the deterministic simulation exactly."

> "That's it — thank you for watching. The full source, report and this demo are in the repository."

---

## Checklist before recording
- [ ] `gcc main.c -o scheduler -pthread -Wall` compiles with 0 errors
- [ ] Terminal window maximized, font large
- [ ] Type slowly, pause after each command
- [ ] Keep total under 3 minutes
