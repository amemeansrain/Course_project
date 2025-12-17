// include/json_parser.h
#ifndef JSON_PARSER_H
#define JSON_PARSER_H

#include <string>
#include <vector>
#include "job.h"

struct Config {
    int max_concurrent_jobs;
    std::vector<Job*> jobs;
};

Config parse_json(const std::string& filename);

#endif