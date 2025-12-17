// include/job.h
#ifndef JOB_H
#define JOB_H

#include <string>
#include <vector>
#include <atomic>

class Job {
public:
    std::string name;
    std::vector<std::string> dep_names;
    std::string command;
    std::string sync;  // Raw sync string, e.g., "barrier:b1" or "semaphore:s1:2"
    std::string sync_type;  // Parsed: "barrier", "mutex", "semaphore"
    std::string sync_name;  // Parsed name
    int degree;  // For semaphore
    std::vector<Job*> parents;
    std::vector<Job*> children;
    std::atomic<int> indegree;

    Job(const std::string& n, const std::vector<std::string>& d, const std::string& c, const std::string& s)
        : name(n), dep_names(d), command(c), sync(s), degree(0), indegree(0) {}
};

#endif