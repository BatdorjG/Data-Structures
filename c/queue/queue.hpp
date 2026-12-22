#pragma once
#include <cstddef>
#include <iostream>
#include <utility>

template <typename T>
class Queue {
    T* data = nullptr;
    std::size_t count = 0;
    std::size_t cap = 0;

    void grow() {
        std::size_t new_cap = (cap == 0) ? 8 : cap * 2;
        T* tmp = new T[new_cap];

        for (std::size_t i = 0; i < count; ++i)
            tmp[i] = std::move(data[i]);

        delete[] data;
        data = tmp;
        cap = new_cap;
    }

public:
    explicit Queue(std::size_t initial_cap = 0) {
        if (initial_cap > 0) {
            data = new T[initial_cap];
            cap = initial_cap;
        }
    }
    
    Queue(const Queue&) = delete;
    Queue& operator=(const Queue&) = delete;

    ~Queue() { delete[] data; }

    bool push(T value) {
        if (count == cap) 
            grow();
        
        data[count++] = std::move(value);
        return true;
    }

    void pop() {
        if (count == 0) 
            return;
        
        for (std::size_t i = 1; i < count; ++i)
            data[i - 1] = data[i];
        --count;
    }

    void print() const {
        for (std::size_t i = 0; i < count; ++i)
            std::cout << data[i] << ' ';
        std::cout << '\n';
    }
};
