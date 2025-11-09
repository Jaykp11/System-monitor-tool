#include <iostream>
#include <fstream>
#include <sstream>
#include <dirent.h>
#include <unistd.h>
#include <vector>
#include <string>
#include <algorithm>
#include <signal.h>
#include <iomanip>
#include <chrono>
#include <thread>
#include <ncurses.h>

using namespace std;

struct Process {
    int pid;
    string name;
    double cpuUsage;
    long memoryUsage;
};

long getTotalCPUTime() {
    ifstream file("/proc/stat");
    string line;
    getline(file, line);
    file.close();
    string cpu;
    long user, nice, system, idle, iowait, irq, softirq;
    stringstream ss(line);
    ss >> cpu >> user >> nice >> system >> idle >> iowait >> irq >> softirq;
    return user + nice + system + idle + iowait + irq + softirq;
}

vector<Process> getProcesses(long prevTotalCPU, vector<pair<int, long>> &prevProcTimes) {
    vector<Process> processes;
    DIR *dir = opendir("/proc");
    struct dirent *entry;
    long totalCPU = getTotalCPUTime();

    while ((entry = readdir(dir)) != nullptr) {
        if (isdigit(entry->d_name[0])) {
            string pidStr = entry->d_name;
            int pid = stoi(pidStr);
            string commPath = "/proc/" + pidStr + "/comm";
            ifstream commFile(commPath);
            string name;
            getline(commFile, name);
            commFile.close();

            string statPath = "/proc/" + pidStr + "/stat";
            ifstream statFile(statPath);
            if (!statFile) continue;
            string dummy;
            long utime, stime;
            for (int i = 0; i < 13; i++) statFile >> dummy;
            statFile >> utime >> stime;
            statFile.close();

            long procTotalTime = utime + stime;
            long prevProcTime = 0;
            for (auto &p : prevProcTimes) {
                if (p.first == pid) {
                    prevProcTime = p.second;
                    break;
                }
            }

            double cpuUsage = 0;
            if (prevTotalCPU != 0)
                cpuUsage = 100.0 * (procTotalTime - prevProcTime) / (double)(totalCPU - prevTotalCPU);

            string statusPath = "/proc/" + pidStr + "/status";
            ifstream statusFile(statusPath);
            string line;
            long memUsage = 0;
            while (getline(statusFile, line)) {
                if (line.find("VmRSS:") != string::npos) {
                    stringstream ss(line);
                    string label;
                    ss >> label >> memUsage;
                    break;
                }
            }
            statusFile.close();

            processes.push_back({pid, name, cpuUsage, memUsage});
            prevProcTimes.push_back({pid, procTotalTime});
        }
    }
    closedir(dir);
    return processes;
}

void drawUI(vector<Process> &processes, char sortBy) {
    clear();
    mvprintw(0, 0, "------------------------------------------------------------");
    mvprintw(1, 0, " SYSTEM MONITOR TOOL (Press Q:Quit | K:Kill | C:Sort CPU | M:Sort MEM)");
    mvprintw(2, 0, "------------------------------------------------------------");
    mvprintw(3, 0, " PID     NAME                    CPU(%%)     MEM(KB)");
    mvprintw(4, 0, "------------------------------------------------------------");

    int row = 5;
    for (auto &p : processes) {
        int color = 1;
        if (p.cpuUsage > 80) color = 3;
        else if (p.cpuUsage > 40) color = 2;

        attron(COLOR_PAIR(color));
        mvprintw(row++, 0, "%-8d %-22s %-10.2f %-10ld",
                 p.pid, p.name.substr(0, 20).c_str(), p.cpuUsage, p.memoryUsage);
        attroff(COLOR_PAIR(color));

        if (row > LINES - 2) break; // prevent overflow
    }
    refresh();
}

void killProcess() {
    echo();
    mvprintw(LINES - 2, 0, "Enter PID to kill: ");
    int pid;
    scanw("%d", &pid);
    noecho();

    if (pid > 0) {
        if (kill(pid, SIGKILL) == 0)
            mvprintw(LINES - 1, 0, "Process %d terminated successfully.", pid);
        else
            mvprintw(LINES - 1, 0, "Error terminating process %d.", pid);
    }
}

int main() {
    initscr();
    noecho();
    cbreak();
    nodelay(stdscr, TRUE);
    curs_set(0);
    start_color();
    init_pair(1, COLOR_GREEN, COLOR_BLACK);
    init_pair(2, COLOR_YELLOW, COLOR_BLACK);
    init_pair(3, COLOR_RED, COLOR_BLACK);

    vector<pair<int, long>> prevProcTimes;
    long prevTotalCPU = 0;
    char sortBy = 'C';
    bool running = true;

    while (running) {
        auto processes = getProcesses(prevTotalCPU, prevProcTimes);
        prevTotalCPU = getTotalCPUTime();

        if (sortBy == 'C')
            sort(processes.begin(), processes.end(), [](const Process &a, const Process &b) { return a.cpuUsage > b.cpuUsage; });
        else
            sort(processes.begin(), processes.end(), [](const Process &a, const Process &b) { return a.memoryUsage > b.memoryUsage; });

        drawUI(processes, sortBy);

        int ch = getch();
        if (ch != ERR) {
            switch (tolower(ch)) {
                case 'q': running = false; break;
                case 'c': sortBy = 'C'; break;
                case 'm': sortBy = 'M'; break;
                case 'k': killProcess(); break;
            }
        }
        this_thread::sleep_for(chrono::seconds(2));
    }

    endwin();
    return 0;
}
