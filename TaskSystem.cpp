// TaskSystem.cpp : the actual code for TaskSystem

#include <iostream>
#include <fstream>    // for reading files
#include <sstream>    // for splitting a line into words
#include "TaskSystem.h"
using namespace std;

// The real work: count lines, words and characters in a file.
// Returns false if the file cannot be read.
// It only uses its own variables, so it needs no mutex.
static bool countFile(string path, long& lines, long& words, long& characters) {
    ifstream file(path);
    if (!file.is_open()) {
        return false;
    }

    lines = 0;
    words = 0;
    characters = 0;

    string line;
    while (getline(file, line)) {
        lines++;
        characters += line.size();

        stringstream stream(line);
        string word;
        while (stream >> word) {
            words++;
        }
    }
    return !file.bad();   // bad() means reading itself went wrong
}

static string priorityName(int priority) {
    if (priority == HIGH) return "High";
    if (priority == MEDIUM) return "Medium";
    return "Low";
}

TaskSystem::~TaskSystem() {
    shutdown();
}

void TaskSystem::print(string message) {
    if (!showLog) return;
    lock_guard<mutex> guard(printMutex);   // unlocks by itself
    cout << message << endl;
}

// Call only while holding dataMutex
bool TaskSystem::hasWaitingTask() {
    return !queues[HIGH].empty() || !queues[MEDIUM].empty() || !queues[LOW].empty();
}

// Call only while holding dataMutex, and only if a task is waiting.
// Checks High first, then Medium, then Low.
int TaskSystem::takeNextTask() {
    int p = HIGH;
    while (queues[p].empty()) {
        p++;
    }
    int id = queues[p].front();
    queues[p].pop();
    return id;
}

void TaskSystem::addTask(string name, string path, int priority, int failCount) {
    {
        lock_guard<mutex> guard(dataMutex);

        int id = tasks.size() + 1;
        tasks.push_back(Task(id, name, path, priority, failCount));
        queues[priority].push(id);

        if (unfinished == 0) {
            batchStart = chrono::steady_clock::now();
        }
        unfinished++;
    }                         // mutex is unlocked here
    workReady.notify_one();   // wake one sleeping worker
}

void TaskSystem::runWorker(int workerId) {
    while (true) {
        int index;
        int attempt;
        bool simulateFailure;
        string path;

        // Part 1: wait for a task and take it (locked)
        {
            unique_lock<mutex> guard(dataMutex);

            // Sleep until there is a task or we are told to stop.
            // The mutex is released while sleeping.
            workReady.wait(guard, [this] { return stopping || hasWaitingTask(); });

            // Stop only when nothing is waiting, so no task is lost
            if (!hasWaitingTask()) {
                break;
            }

            index = takeNextTask() - 1;
            tasks[index].status = "Processing";
            tasks[index].workerId = workerId;
            attemptsByWorker[workerId - 1]++;

            // Copy what we need, so we can work without the mutex
            path = tasks[index].filePath;
            attempt = tasks[index].retries + 1;
            simulateFailure = tasks[index].retries < tasks[index].timesToFail;
        }

        string label = "Worker " + to_string(workerId) + ": task " + to_string(index + 1);
        print(label + (attempt == 1 ? " first attempt" : " retry " + to_string(attempt - 1)));

        // Part 2: do the work (NOT locked)
        long lines = 0, words = 0, characters = 0;
        auto start = chrono::steady_clock::now();
        bool readOk = countFile(path, lines, words, characters);
        auto end = chrono::steady_clock::now();
        double ms = chrono::duration<double, milli>(end - start).count();

        string error;
        if (!readOk) error = "cannot read file " + path;
        else if (simulateFailure) error = "simulated failure";

        // Part 3: if we will retry, wait first (NOT locked)
        bool retry = !error.empty() && attempt <= maxRetries;
        if (retry) {
            int delay = backoffMs * (1 << (attempt - 1));   // 100, then 200
            print(label + " failed (" + error + "), retrying in " + to_string(delay) + " ms");
            this_thread::sleep_for(chrono::milliseconds(delay));
        }

        // Part 4: record the result (locked)
        string result;
        {
            lock_guard<mutex> guard(dataMutex);
            Task& task = tasks[index];   // & = the real task, not a copy
            task.timeMs += ms;
            task.error = error;

            if (error.empty()) {
                task.status = "Completed";
                task.lines = lines;
                task.words = words;
                task.characters = characters;
                result = " completed";
            } else if (retry) {
                task.retries++;
                task.status = "Pending";
                queues[task.priority].push(task.id);
            } else {
                task.status = "Failed";
                result = " failed permanently (" + error + ")";
            }

            if (!retry) {
                unfinished--;
                if (unfinished == 0) {
                    auto now = chrono::steady_clock::now();
                    totalSeconds += chrono::duration<double>(now - batchStart).count();
                }
            }
        }

        if (retry) {
            workReady.notify_one();
        } else {
            print(label + result);
            allDone.notify_all();   // the waiter checks if unfinished is 0
        }
    }
}

bool TaskSystem::startWorkers(int count) {
    if (count < 1 || isRunning()) {
        return false;
    }
    {
        lock_guard<mutex> guard(dataMutex);
        stopping = false;
        attemptsByWorker.assign(count, 0);
        if (unfinished > 0) {
            batchStart = chrono::steady_clock::now();
        }
    }
    for (int i = 1; i <= count; i++) {
        workers.push_back(thread(&TaskSystem::runWorker, this, i));
    }
    return true;
}

// Sleeps until every task is Completed or Failed
void TaskSystem::waitUntilDone() {
    if (!isRunning()) return;   // nobody would ever finish them
    unique_lock<mutex> guard(dataMutex);
    allDone.wait(guard, [this] { return unfinished == 0; });
}

// Graceful shutdown: finish the queued tasks, then end the threads
void TaskSystem::shutdown() {
    {
        lock_guard<mutex> guard(dataMutex);
        stopping = true;
    }
    workReady.notify_all();   // wake everyone so they can see the flag

    for (int i = 0; i < (int)workers.size(); i++) {
        workers[i].join();
    }
    workers.clear();
}

// Only the main thread changes the workers list
bool TaskSystem::isRunning() {
    return !workers.empty();
}

void TaskSystem::showTasks() {
    lock_guard<mutex> guard(dataMutex);
    if (tasks.empty()) {
        cout << "No tasks yet." << endl;
        return;
    }
    for (int i = 0; i < (int)tasks.size(); i++) {
        Task& t = tasks[i];
        cout << "ID: " << t.id << " | " << t.name
             << " | " << priorityName(t.priority)
             << " | " << t.status
             << " | Retries: " << t.retries
             << " | Worker: " << (t.workerId == 0 ? "-" : to_string(t.workerId))
             << " | Time: " << t.timeMs << " ms";
        if (t.status == "Completed") {
            cout << " | Lines: " << t.lines << " Words: " << t.words
                 << " Chars: " << t.characters;
        }
        if (t.status == "Failed") {
            cout << " | Reason: " << t.error;
        }
        cout << endl;
    }
}

// Call only while no task is being processed
int TaskSystem::countStatus(string status) {
    lock_guard<mutex> guard(dataMutex);
    int count = 0;
    for (int i = 0; i < (int)tasks.size(); i++) {
        if (tasks[i].status == status) count++;
    }
    return count;
}

void TaskSystem::showStatistics() {
    int completed = countStatus("Completed");
    int failed = countStatus("Failed");
    int pending = countStatus("Pending");
    int processing = countStatus("Processing");

    lock_guard<mutex> guard(dataMutex);
    int retries = 0;
    double finishedTime = 0;
    for (int i = 0; i < (int)tasks.size(); i++) {
        retries += tasks[i].retries;
        if (tasks[i].status == "Completed" || tasks[i].status == "Failed") {
            finishedTime += tasks[i].timeMs;
        }
    }
    int finished = completed + failed;

    cout << "Total tasks:   " << tasks.size() << endl;
    cout << "Completed:     " << completed << endl;
    cout << "Failed:        " << failed << endl;
    cout << "Pending:       " << pending << endl;
    cout << "Processing:    " << processing << endl;
    cout << "Total retries: " << retries << endl;
    cout << "Total processing time (includes retry waits): " << totalSeconds << " s" << endl;
    cout << "Average work time per finished task: "
         << (finished == 0 ? 0 : finishedTime / finished) << " ms" << endl;
    cout << "Workers running: " << workers.size() << endl;
    cout << "Attempts per worker (since workers were last started):" << endl;
    for (int i = 0; i < (int)attemptsByWorker.size(); i++) {
        cout << "  Worker " << i + 1 << " ran " << attemptsByWorker[i] << " attempts" << endl;
    }
}

// Set these before starting the workers
void TaskSystem::setLog(bool value) {
    showLog = value;
}

void TaskSystem::setBackoff(int milliseconds) {
    backoffMs = milliseconds;
}
