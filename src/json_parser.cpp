// src/json_parser.cpp
#include "../include/json_parser.h"
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <iostream>
#include <thread> 
#include <nlohmann/json.hpp>

using json = nlohmann::json;

Config parse_json(const std::string& filename) {
    Config config;
    
    try {
        std::ifstream file(filename);
        if (!file.is_open()) {
            throw std::runtime_error("Cannot open config file: " + filename);
        }
        
        json j;
        file >> j;
        
        // Читаем максимальное количество параллельных джобов
        if (j.contains("max_concurrent_jobs")) {
            config.max_concurrent_jobs = j["max_concurrent_jobs"];
        } else {
            config.max_concurrent_jobs = std::thread::hardware_concurrency();
        }
        
        // Читаем джобы
        if (!j.contains("jobs") || !j["jobs"].is_array()) {
            throw std::runtime_error("No 'jobs' array in config");
        }
        
        for (const auto& job_node : j["jobs"]) {
            std::string name = job_node["name"];
            std::vector<std::string> deps;
            
            if (job_node.contains("dependencies") && job_node["dependencies"].is_array()) {
                for (const auto& dep : job_node["dependencies"]) {
                    deps.push_back(dep);
                }
            }
            
            std::string command = job_node["command"];
            std::string sync = job_node.value("sync", "");
            
            config.jobs.push_back(new Job(name, deps, command, sync));
        }
        
    } catch (const std::exception& e) {
        throw std::runtime_error(std::string("Failed to parse JSON: ") + e.what());
    }
    
    return config;
}