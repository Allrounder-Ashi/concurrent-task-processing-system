// Task.h : describes what one task looks like

#ifndef TASK_H
#define TASK_H

#include <string>
using namespace std;

// Smaller number = more important
const int HIGH = 0;
const int MEDIUM = 1;
const int LOW = 2;

class Task {
public:
    int id;
    string name;
    string filePath;        // the text file this task counts
    int priority;           // HIGH, MEDIUM or LOW
    string status = "Pending";
    int retries = 0;        // attempts after the first one
    int timesToFail;        // simulated failures (for testing)
    int workerId = 0;       // last worker that ran it (0 = none yet)
    double timeMs = 0;      // time spent working, all attempts added
    long lines = 0;
    long words = 0;
    long characters = 0;    // newline characters are not counted
    string error;           // why the last attempt failed

    Task(int taskId, string taskName, string path, int taskPriority, int failCount) {
        id = taskId;
        name = taskName;
        filePath = path;
        priority = taskPriority;
        timesToFail = failCount;
    }
};

#endif
