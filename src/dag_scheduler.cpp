// src/dag_scheduler.cpp (исправленная версия - полная)
#include "../include/dag_scheduler.h"
#include "../include/json_parser.h"
#include <iostream>
#include <queue>
#include <set>
#include <thread>
#include <functional>
#include <stdexcept>
#include <mutex>
#include <fstream>
#include <sstream>
#include <cstdlib>

// Конструктор: инициализация планировщика из конфигурационного файла
DagScheduler::DagScheduler(const std::string& config_file) : has_error(false), active_jobs(0) {
    auto config = parse_json(config_file);  // Парсинг JSON-конфига
    max_concurrent_jobs = config.max_concurrent_jobs;  // Установка лимита параллелизма
    global_semaphore = new MySemaphore(max_concurrent_jobs);  // Создание глобального семафора
    
    build_graph(config.jobs);  // Построение графа задач
    if (!check_correctness()) {  // Проверка корректности графа
        throw std::runtime_error("Invalid DAG: cycles, not connected, or missing start/end jobs");
    }
    build_sync_primitives();  // Построение синхронизационных примитивов

    // Инициализация статусов всех задач как "невыполненные" (0)
    for (const auto& pair : job_map) {
        job_status[pair.second] = 0;
    }
}

// Деструктор: очистка динамической памяти
DagScheduler::~DagScheduler() {
    for (auto pair : job_map) {
        delete pair.second;  // Удаление объектов Job
    }
    delete global_semaphore;  // Удаление глобального семафора
}

// Запись результата выполнения задачи
void DagScheduler::record_job_result(Job* job, int exit_code) {
    std::lock_guard<std::mutex> lock(sched_mtx);  // Защита от гонок данных
    if (exit_code == 0) {
        job_status[job] = 1;  // Успешное выполнение
    } else {
        job_status[job] = -1;  // Ошибка выполнения
        has_error.store(true);  // Установка глобального флага ошибки
    }
}

// Построение графа зависимостей из списка задач
void DagScheduler::build_graph(const std::vector<Job*>& jobs_list) {
    // Создание карты задач по именам
    for (auto job : jobs_list) {
        job_map[job->name] = job;
    }
    
    // Установка связей родитель-потомок между задачами
    for (auto job : jobs_list) {
        for (const auto& dep_name : job->dep_names) {
            auto it = job_map.find(dep_name);  // Поиск зависимости
            if (it == job_map.end()) {
                throw std::runtime_error("Missing dependency: " + dep_name);
            }
            Job* parent = it->second;  // Родительская задача
            job->parents.push_back(parent);  // Добавление родителя
            parent->children.push_back(job);  // Добавление потомка
        }
        // Установка счетчика входящих зависимостей (индекс)
        job->indegree.store(static_cast<int>(job->parents.size()));
    }
}

// Проверка наличия циклов в графе (Depth-First Search)
bool DagScheduler::has_cycle() {
    std::map<Job*, std::string> status;  // Статусы вершин: "", "visiting", "visited"
    std::function<bool(Job*)> dfs = [&](Job* job) -> bool {
        if (status[job] == "visiting") return true;  // Найден цикл!
        if (status[job] == "visited") return false;  // Уже проверено
        status[job] = "visiting";  // Начинаем обработку вершины
        for (auto child : job->children) {
            if (dfs(child)) return true;  // Рекурсивный поиск
        }
        status[job] = "visited";  // Завершили обработку
        return false;
    };
    
    // Запуск DFS для всех компонент связности
    for (const auto& pair : job_map) {
        if (dfs(pair.second)) return true;
    }
    return false;
}

// Проверка связности графа (BFS)
bool DagScheduler::is_connected() {
    if (job_map.empty()) return true;  // Пустой граф считается связным
    
    // Построение неориентированного графа для проверки связности
    std::map<Job*, std::set<Job*>> undir;
    for (const auto& pair : job_map) {
        Job* job = pair.second;
        for (auto parent : job->parents) {
            undir[job].insert(parent);  // Ребро в обе стороны
            undir[parent].insert(job);
        }
    }
    
    // BFS по графу
    std::map<Job*, bool> visited;
    std::queue<Job*> q;
    Job* start = job_map.begin()->second;  // Начинаем с первой вершины
    q.push(start);
    visited[start] = true;
    size_t count = 1;  // Счетчик посещенных вершин
    
    while (!q.empty()) {
        Job* u = q.front(); q.pop();
        for (auto v : undir[u]) {  // Все соседи
            if (!visited[v]) {
                visited[v] = true;
                q.push(v);
                ++count;
            }
        }
    }
    
    return count == job_map.size();  // Все вершины должны быть посещены
}

// Комплексная проверка корректности графа
bool DagScheduler::check_correctness() {
    if (has_cycle()) return false;  // Граф должен быть ациклическим
    if (!is_connected()) return false;  // Граф должен быть связным
    
    // Проверка наличия стартовых и конечных задач
    bool has_start = false, has_end = false;
    for (const auto& pair : job_map) {
        Job* job = pair.second;
        if (job->indegree == 0) has_start = true;  // Нет зависимостей = стартовая
        if (job->children.empty()) has_end = true;  // Нет потомков = конечная
    }
    return has_start && has_end;  // Должны быть обе
}

// Парсинг строки синхронизации задачи
void DagScheduler::parse_sync(Job* job) {
    std::string sync_str = job->sync;
    if (sync_str.empty()) {
        job->sync_type = "";  // Нет синхронизации
        return;
    }
    
    // Формат: "тип:имя" или "тип:имя:степень"
    auto pos = sync_str.find(':');
    if (pos == std::string::npos) {
        throw std::runtime_error("Invalid sync format for job " + job->name + ": " + sync_str);
    }
    
    job->sync_type = sync_str.substr(0, pos);  // Тип синхронизации
    std::string rest = sync_str.substr(pos + 1);
    
    // Обработка разных типов синхронизации
    if (job->sync_type == "semaphore") {
        auto pos2 = rest.rfind(':');
        if (pos2 != std::string::npos) {
            job->sync_name = rest.substr(0, pos2);  // Имя семафора
            job->degree = std::stoi(rest.substr(pos2 + 1));  // Степень
        } else {
            job->sync_name = rest;
            job->degree = 1;  // Значение по умолчанию
        }
    } else if (job->sync_type == "mutex") {
        job->sync_name = rest;  // Имя мьютекса
        job->degree = 1;  // Фиксированная степень
    } else if (job->sync_type == "barrier") {
        job->sync_name = rest;  // Имя барьера
        job->degree = 0;  // Нет степени
    } else {
        throw std::runtime_error("Unknown sync type for job " + job->name + ": " + job->sync_type);
    }
}

// Создание синхронизационных примитивов для всех задач
void DagScheduler::build_sync_primitives() {
    int singleton_id = 0;  // Счетчик для автоматических имен
    
    for (const auto& pair : job_map) {
        Job* job = pair.second;
        parse_sync(job);  // Парсинг строки синхронизации
        
        std::string sync_name = job->sync_name;
        // Автогенерация имени для примитивов без явного имени
        if (sync_name.empty() && !job->sync_type.empty()) {
            sync_name = "singleton_" + std::to_string(++singleton_id);
            job->sync_name = sync_name;
        }
        
        // Создание мьютексов
        if (job->sync_type == "mutex") {
            if (mutexes.find(sync_name) == mutexes.end()) {
                mutexes[sync_name] = std::make_shared<std::mutex>();  // Общий мьютекс
            }
        } 
        // Создание семафоров
        else if (job->sync_type == "semaphore") {
            if (semaphores.find(sync_name) == semaphores.end()) {
                if (job->degree <= 0) {
                    throw std::runtime_error("Invalid degree for semaphore " + sync_name);
                }
                semaphores[sync_name] = std::make_shared<MySemaphore>(job->degree);
            }
        }
        // Примечание: барьеры не реализованы в этой версии
    }
}

// Выполнение одной задачи
void DagScheduler::execute_job(Job* job) {
    // Проверка глобальной ошибки
    if (has_error.load()) {
        // Освобождаем глобальный семафор сразу при ошибке
        global_semaphore->release();
        if (active_jobs.fetch_sub(1) == 1) {  // Последняя активная задача
            done_cv.notify_one();  // Пробуждение основного потока
        }
        return;
    }

    std::cout << "Starting job: " << job->name << std::endl;

    // Захватываем специфичные примитивы синхронизации
    if (job->sync_type == "mutex") {
        mutexes[job->sync_name]->lock();  // Эксклюзивный доступ
    } else if (job->sync_type == "semaphore") {
        std::cout << "DEBUG BEFORE ACQUIRE: " << job->name 
                << " trying to get semaphore " << job->sync_name << std::endl;
        semaphores[job->sync_name]->acquire();  // Захват семафора
        std::cout << "DEBUG AFTER ACQUIRE: " << job->name 
                << " got semaphore " << job->sync_name << std::endl;
    }

    // Выполняем команду (системный вызов)
    int res = system(job->command.c_str());

    // Освобождаем специфичные примитивы синхронизации
    if (job->sync_type == "mutex") {
        mutexes[job->sync_name]->unlock();
    } else if (job->sync_type == "semaphore") {
        std::cout << "DEBUG: Job " << job->name << " releasing semaphore " 
                  << job->sync_name << std::endl;
        semaphores[job->sync_name]->release();
    }

    // Записываем результат
    record_job_result(job, res);

    if (res != 0) {
        std::cout << "Error in job: " << job->name << " (exit code: " << res << ")" << std::endl;
        has_error.store(true);  // Установка флага ошибки
    } else {
        std::cout << "Completed job: " << job->name << std::endl;
    }

    // Уведомляем дочерние задачи (уменьшаем их indegree)
    for (auto ch : job->children) {
        int prev = ch->indegree.fetch_sub(1);  // Атомарное уменьшение
        if (prev == 1) {  // Если это была последняя зависимость
            // Запуск дочерней задачи в отдельном потоке (не прямой рекурсивный вызов!)
            std::thread([this, ch]() {
                schedule(ch);
            }).detach();
        }
    }

    // Освобождаем глобальный семафор
    global_semaphore->release();
    
    // Проверяем, была ли это последняя активная задача
    if (active_jobs.fetch_sub(1) == 1) {
        std::lock_guard<std::mutex> lock(sched_mtx);
        done_cv.notify_one();  // Пробуждение основного потока
    }
}

// Планирование задачи на выполнение
void DagScheduler::schedule(Job* job) {
    if (has_error.load()) return;  // Пропуск при наличии ошибки
    
    std::cout << "SCHEDULE: Trying to acquire GLOBAL semaphore for " << job->name 
              << " (max: " << max_concurrent_jobs << ")" << std::endl;
    global_semaphore->acquire();  // Ограничение параллелизма
    
    active_jobs.fetch_add(1);  // Увеличение счетчика активных задач
    
    std::cout << "SCHEDULE: Got GLOBAL semaphore for " << job->name 
              << ", starting thread" << std::endl;
    
    // Запуск задачи в отдельном потоке
    std::thread t(&DagScheduler::execute_job, this, job);
    t.detach();  // Отсоединение потока (управление через done_cv)
    std::cout << "SCHEDULE: Thread detached for " << job->name << std::endl;
}

// Основной метод запуска планировщика
void DagScheduler::run() {
    // Запускаем все начальные задачи (без зависимостей)
    for (const auto& pair : job_map) {
        Job* job = pair.second;
        if (job->indegree == 0) {  // Стартовые задачи
            std::thread([this, job]() {
                schedule(job);  // Запуск в отдельном потоке
            }).detach();
        }
    }
    
    // Ожидание завершения всех задач
    std::unique_lock<std::mutex> lk(sched_mtx);
    done_cv.wait(lk, [this] { 
        return active_jobs.load() == 0;  // Условие: нет активных задач
    });
    
    generate_dot();  // Генерация визуализации графа

    if (has_error.load()) {
        std::cout << "DAG execution aborted due to error" << std::endl;
    } else {
        std::cout << "DAG execution completed successfully" << std::endl;
    }
}

// Генерация DOT-файла для визуализации графа
void DagScheduler::generate_dot() const {
    std::ofstream dot("dag.dot");  // Создание файла
    dot << "digraph DAG {\n";
    dot << "    rankdir=TB;\n";  // Направление сверху вниз
    dot << "    node [shape=box, style=filled, fontname=\"Helvetica\"];\n";

    // Создание узлов (задач)
    for (const auto& pair : job_map) {
        Job* job = pair.second;
        std::stringstream label;
        label << job->name;  // Имя задачи
        
        // Добавление информации о синхронизации
        if (!job->sync_name.empty() && job->sync_type != "") {
            label << "\\n[" << job->sync_type.substr(0,3);  // Сокращенное название
            if (job->sync_type == "semaphore" && job->degree > 0) {
                label << ":" << job->degree;  // Степень семафора
            }
            label << "]";
        }

        // Цвет в зависимости от статуса выполнения
        std::string color = "lightgray";  // Не выполнено
        if (job_status.at(job) == 1) color = "lightgreen";  // Успешно
        else if (job_status.at(job) == -1) color = "lightcoral";  // Ошибка

        dot << "    \"" << job->name << "\" [label=\"" << label.str() 
            << "\", fillcolor=" << color << "];\n";
    }

    // Создание ребер (зависимостей)
    for (const auto& pair : job_map) {
        Job* job = pair.second;
        for (auto child : job->children) {
            dot << "    \"" << job->name << "\" -> \"" << child->name << "\";\n";
        }
    }

    dot << "}\n";
    dot.close();

    // Попытка автоматической генерации PNG через Graphviz
    int ret = system("dot -Tpng dag.dot -o dag.png");
    if (ret == 0) {
        std::cout << "Graph saved as dag.png (Graphviz DOT + PNG)" << std::endl;
    } else {
        std::cout << "Graph saved as dag.dot (install Graphviz to generate PNG: 'dot -Tpng dag.dot -o dag.png')" << std::endl;
    }
}