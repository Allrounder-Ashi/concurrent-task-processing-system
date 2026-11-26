# Concurrent Task Processing System

A C++17 program in which a pool of worker threads counts the lines, words and
characters of text files, with priorities, retries and benchmarking.
It runs on one machine and uses only the standard library.

## Architecture

    addTask --> High / Medium / Low queues --> Worker threads --> Task results
                          ^                          |
                          +---- retry (backoff) -----+

## Features
- Worker pool using `thread`, `mutex`, `condition_variable`, `lock_guard`, `unique_lock`
- Graceful shutdown that finishes queued tasks first
- 1 to 32 workers, or automatic
- Three priority levels, first-in first-out within each level
- Real file-processing workload
- Simulated failures, 2 retries, exponential backoff (100 ms, 200 ms)
- Per-task metrics, system statistics and a CSV benchmark

## How to run

    g++ -std=c++17 -pthread main.cpp TaskSystem.cpp -o tasks
    ./tasks

Quick demo: choose 2 (sample tasks), 3 (start workers), 4 (tasks), 5 (statistics).

## Test cases

| Test | Steps | Expected |
|---|---|---|
| Priority | 2, 3, 1 worker | High tasks run first |
| Retries | add a task with 1 simulated failure | Completed, Retries 1 |
| Permanent failure | add a task with 3 simulated failures | Failed, Retries 2 |
| Missing file | path `nofile.txt` | Failed with reason |
| Bad input | letters or 99 in the menu | Asks again |
| Empty list | 4 at start | "No tasks yet." |

## Benchmark
40 tasks over 4 sample files (20,000 lines each), average of 3 runs, same failure
pattern every run, retry delay set to 0. Measured on a 2-CPU Linux container.

| Workers | Avg time (s) | Speedup | Efficiency |
|---|---|---|---|
| 1 | 0.390 | 1.00x | 100% |
| 2 | 0.239 | 1.63x | 82% |
| 4 | 0.239 | 1.63x | 41% |
| 8 | 0.257 | 1.52x | 19% |

More workers than CPU threads gave no further gain here. Run the benchmark on
your own computer and replace this table.

## Limitations
- A worker waits during retry backoff and takes no other task meanwhile
- A steady stream of High tasks could delay Low tasks
- Failures are simulated; crashed threads are not replaced
- Tasks are not saved after the program closes
- The menu waits for running tasks to finish before accepting new input
