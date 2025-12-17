// main.cpp
#include "include/dag_scheduler.h"
#include <iostream>
#include <exception>

int main() {
    try {
        std::string config_file;
        std::cout << "Enter config file name (from data/ folder): ";
        std::cin >> config_file;
        
        DagScheduler scheduler("../data/" + config_file);
        scheduler.run();
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }
    return 0;
}