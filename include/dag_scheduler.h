// include/dag_scheduler.h
#ifndef DAG_SCHEDULER_H
#define DAG_SCHEDULER_H

#include "job.h"
#include "my_semaphore.h"  // <-- НОВЫЙ ФАЙЛ
#include <map>
#include <vector>
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <string>
#include <memory>
#include <thread>

class DagScheduler {
private:
    std::map<std::string, Job*> job_map;
    std::map<std::string, std::shared_ptr<std::mutex>> mutexes;
    std::map<std::string, std::shared_ptr<MySemaphore>> semaphores;
    std::atomic<bool> has_error;
    std::atomic<int> active_jobs;
    std::mutex sched_mtx;
    std::condition_variable done_cv;
    std::map<Job*, int> job_status;
    MySemaphore* global_semaphore;
    int max_concurrent_jobs;

    void build_graph(const std::vector<Job*>& jobs);
    bool check_correctness();
    bool has_cycle();
    bool is_connected();
    void parse_sync(Job* job);
    void build_sync_primitives();
    void execute_job(Job* job);
    void schedule(Job* job);
    void generate_dot() const;
    void record_job_result(Job* job, int exit_code);
    
public:
    DagScheduler(const std::string& config_file);
    ~DagScheduler();
    void run();
};

#endif