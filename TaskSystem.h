// TaskSystem.h : lists what our system can do

#ifndef TASKSYSTEM_H
#define TASKSYSTEM_H

#include <string>
#include <vector>
#include <queue>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <chrono>
#include "Task.h"
using namespace std;

class TaskSystem {
private:
    vector<Task> tasks;            // every task, kept permanently
    queue<int> queues[3];          // waiting IDs: one queue per priority
    vector<thread> workers;
    vector<int> attemptsByWorker;  // how many attempts each worker ran

    mutex dataMutex;               // protects all the shared data
    mutex printMutex;              // stops messages getting mixed up
    condition_variable workReady;  // wakes sleeping workers
    condition_variable allDone;    // wakes whoever waits for the tasks

    bool stopping = false;
    int unfinished = 0;            // tasks not yet Completed or Failed
    const int maxRetries = 2;      // 1 first attempt + 2 retries
    int backoffMs = 100;           // wait before retry 1, doubles after
    bool showLog = true;

    chrono::steady_clock::time_point batchStart;
    double totalSeconds = 0;       // time during which work was pending

    bool hasWaitingTask();
    int takeNextTask();
    void print(string message);
    void runWorker(int workerId);

public:
    ~TaskSystem();                 // stops the workers automatically

    void addTask(string name, string path, int priority, int failCount);
    bool startWorkers(int count);
    void waitUntilDone();
    void shutdown();
    bool isRunning();

    void showTasks();
    void showStatistics();
    int countStatus(string status);
    void setLog(bool value);
    void setBackoff(int milliseconds);
};

#endif
