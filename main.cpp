// main.cpp : the menu, input checking and the benchmark

#include <iostream>
#include <fstream>
#include <string>
#include <chrono>
#include <thread>
#include "TaskSystem.h"
using namespace std;

const int MAX_WORKERS = 32;
const int SAMPLE_FILES = 4;

// Removes spaces from both ends
string trim(string text) {
    size_t first = text.find_first_not_of(" \t\r");
    if (first == string::npos) return "";
    size_t last = text.find_last_not_of(" \t\r");
    return text.substr(first, last - first + 1);
}

// Asks for text until it is not empty. Returns false if input ends.
bool readText(string prompt, string& text) {
    while (true) {
        cout << prompt;
        if (!getline(cin, text)) return false;
        text = trim(text);
        if (!text.empty()) return true;
        cout << "This cannot be empty." << endl;
    }
}

// Asks until the user types a whole number from low to high
bool readNumber(string prompt, int low, int high, int& number) {
    string text;
    while (readText(prompt, text)) {
        // digits only, and short enough that stoi cannot overflow
        if (text.size() <= 4 && text.find_first_not_of("0123456789") == string::npos) {
            number = stoi(text);
            if (number >= low && number <= high) return true;
        }
        cout << "Enter a number from " << low << " to " << high << "." << endl;
    }
    return false;
}

string sampleName(int i) {
    return "sample_" + to_string(i % SAMPLE_FILES + 1) + ".txt";
}

// Writes the text files that the sample tasks and benchmark read
bool createSampleFiles() {
    for (int i = 0; i < SAMPLE_FILES; i++) {
        ofstream file(sampleName(i));
        if (!file.is_open()) return false;
        for (int line = 0; line < 20000; line++) {
            file << "the quick brown fox jumps over the lazy dog\n";
        }
        file.close();
        if (file.fail()) return false;
    }
    return true;
}

// Fixed pattern, so every run has exactly the same failures
int sampleFailCount(int i) {
    if (i % 10 == 3) return 1;   // fails once
    if (i % 10 == 6) return 2;   // fails twice
    if (i % 10 == 9) return 3;   // fails every attempt
    return 0;
}

void addSampleTasks(TaskSystem& system, int count) {
    for (int i = 0; i < count; i++) {
        system.addTask("Sample " + to_string(i + 1), sampleName(i), i % 3, sampleFailCount(i));
    }
}

void runBenchmark() {
    const int TASKS = 40;
    const int RUNS = 3;
    int workerCounts[4] = {1, 2, 4, 8};

    if (!createSampleFiles()) {
        cout << "Could not create the sample files." << endl;
        return;
    }
    ofstream file("results.csv");
    if (!file.is_open()) {
        cout << "Could not open results.csv" << endl;
        return;
    }

    string header = "workers,avg_seconds,speedup,efficiency_percent,completed,failed";
    cout << "CPU threads on this computer: " << thread::hardware_concurrency() << endl;
    cout << header << endl;
    file << header << endl;

    double singleTime = 0;
    for (int i = 0; i < 4; i++) {
        int count = workerCounts[i];
        double total = 0;
        int completed = 0, failed = 0;

        for (int run = 0; run < RUNS; run++) {
            TaskSystem test;
            test.setLog(false);
            test.setBackoff(0);   // measure the work, not the waiting
            addSampleTasks(test, TASKS);

            auto start = chrono::steady_clock::now();
            test.startWorkers(count);
            test.waitUntilDone();
            auto end = chrono::steady_clock::now();
            total += chrono::duration<double>(end - start).count();

            completed = test.countStatus("Completed");
            failed = test.countStatus("Failed");
        }

        double average = total / RUNS;
        if (count == 1) singleTime = average;
        double speedup = singleTime / average;
        double efficiency = speedup / count * 100;

        string row = to_string(count) + "," + to_string(average) + ","
            + to_string(speedup) + "," + to_string(efficiency) + ","
            + to_string(completed) + "," + to_string(failed);
        cout << row << endl;
        file << row << endl;
    }
    cout << "Results saved to results.csv" << endl;
}

// Returns false if input ends in the middle
bool addTaskFromUser(TaskSystem& system) {
    string name, path;
    int priority, failCount;
    if (!readText("Task name: ", name)) return false;
    if (!readText("Text file path: ", path)) return false;
    if (!readNumber("Priority (1 High, 2 Medium, 3 Low): ", 1, 3, priority)) return false;
    if (!readNumber("Simulated failures (0 to 3): ", 0, 3, failCount)) return false;

    system.addTask(name, path, priority - 1, failCount);
    cout << "Task added." << endl;
    return true;
}

int main() {
    TaskSystem system;
    int choice;

    while (true) {
        cout << "\n1. Add task\n2. Add 12 sample tasks\n3. Start workers\n"
             << "4. Show tasks\n5. Statistics\n6. Stop workers\n"
             << "7. Benchmark\n8. Exit\n";
        if (!readNumber("Choice: ", 1, 8, choice)) break;

        if (choice == 1) {
            if (!addTaskFromUser(system)) break;
        } else if (choice == 2) {
            if (createSampleFiles()) {
                addSampleTasks(system, 12);
                cout << "Sample tasks added." << endl;
            } else {
                cout << "Could not create the sample files." << endl;
            }
        } else if (choice == 3) {
            if (system.isRunning()) {
                cout << "Workers are already running. Stop them first." << endl;
                continue;
            }
            int count;
            if (!readNumber("Number of workers (1 to 32, 0 = automatic): ",
                            0, MAX_WORKERS, count)) break;
            if (count == 0) {
                count = thread::hardware_concurrency();
                if (count == 0) count = 2;   // 0 means "unknown"
                if (count > MAX_WORKERS) count = MAX_WORKERS;
            }
            system.startWorkers(count);
            cout << count << " workers started." << endl;
        } else if (choice == 4) {
            system.showTasks();
        } else if (choice == 5) {
            system.showStatistics();
        } else if (choice == 6) {
            system.shutdown();
            cout << "Workers stopped." << endl;
        } else if (choice == 7) {
            runBenchmark();
        } else {
            break;
        }

        // Let running workers finish before showing the menu again
        system.waitUntilDone();
    }

    system.shutdown();
    return 0;
}
