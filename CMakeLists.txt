# CMakeLists.txt
cmake_minimum_required(VERSION 3.16)
project(DagScheduler)

find_package(nlohmann_json 3.2.0 REQUIRED)
find_package(Threads REQUIRED)

# Убрать semaphore.cpp - вся реализация в заголовке
add_executable(dag_scheduler 
    main.cpp 
    src/json_parser.cpp 
    src/dag_scheduler.cpp 
    src/job.cpp
    # src/semaphore.cpp  <-- УБРАТЬ
)

target_include_directories(dag_scheduler PRIVATE include)
target_link_libraries(dag_scheduler 
    Threads::Threads 
    nlohmann_json::nlohmann_json
)

set_target_properties(dag_scheduler PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)

if(MSVC)
    target_compile_options(dag_scheduler PRIVATE /W4 /WX)
else()
    target_compile_options(dag_scheduler PRIVATE -Wall -Wextra -Werror -pthread)
endif()