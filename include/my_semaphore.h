// include/my_semaphore.h
#ifndef MY_SEMAPHORE_H
#define MY_SEMAPHORE_H

// Защита от множественного включения заголовочного файла

#include <mutex>               // Для std::mutex - мьютекса для синхронизации
#include <condition_variable>  // Для std::condition_variable - условной переменной для ожидания
#include <iostream>            // Для std::cout - вывода отладочной информации

class MySemaphore {
private:
    int count;                    // Счетчик семафора (количество доступных ресурсов)
    std::mutex mtx;               // Мьютекс для защиты доступа к count
    std::condition_variable cv;   // Условная переменная для блокировки/пробуждения потоков

public:
    // Конструктор с параметром по умолчанию (1)
    MySemaphore(int initial = 1) : count(initial) {
        // Отладочный вывод начального значения счетчика
        std::cout << "MySemaphore created with count=" << count << std::endl;
    }

    // Метод для захвата семафора (уменьшение счетчика)
    void acquire() {
        std::unique_lock<std::mutex> lock(mtx);  // Блокируем мьютекс
        std::cout << "MySemaphore::acquire() - waiting, count=" << count << std::endl;
        
        // Ждем, пока условие не станет истинным (count > 0)
        cv.wait(lock, [this]() { 
            std::cout << "MySemaphore::acquire() - checking, count=" << count << std::endl;
            return count > 0;  // Условие: есть свободные ресурсы
        });
        
        count--;  // Захватываем ресурс (уменьшаем счетчик)
        std::cout << "MySemaphore::acquire() - acquired, new count=" << count << std::endl;
        // При выходе из метода unique_lock автоматически разблокирует мьютекс
    }

    // Метод для освобождения семафора (увеличение счетчика)
    void release() {
        std::unique_lock<std::mutex> lock(mtx);  // Блокируем мьютекс
        std::cout << "MySemaphore::release() - before, count=" << count << std::endl;
        
        count++;  // Освобождаем ресурс (увеличиваем счетчик)
        
        std::cout << "MySemaphore::release() - after, count=" << count << ", notifying" << std::endl;
        cv.notify_all();  // Пробуждаем ВСЕ ожидающие потоки
    }
};

#endif