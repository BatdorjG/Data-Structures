#pragma once
#include <bit>
#include <cstddef>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <utility>

template<class T>
class Queue {
    std::allocator<T> alloc;
    T* data = nullptr;
    std::size_t head = 0, count = 0, cap = 0;
    static constexpr auto max_cap =
        std::bit_floor(static_cast<std::size_t>(-1) / sizeof(T));

    std::size_t index(std::size_t i) const noexcept {
        return (head + i) & (cap - 1);
    }

    void grow() {
        if (cap >= max_cap)
            throw std::length_error("Queue capacity exceeded");

        const auto new_cap = cap ? cap * 2 : 8;
        T* tmp = alloc.allocate(new_cap);
        std::size_t i = 0;
        
        try {
            for (; i < count; ++i)
                std::construct_at(tmp + i, std::move_if_noexcept(data[index(i)]));
        } catch (...) {
            std::destroy_n(tmp, i);
            alloc.deallocate(tmp, new_cap);
            throw;
        }
        
        for (std::size_t j = 0; j < count; ++j)
            std::destroy_at(data + index(j));
        
        if (data) 
            alloc.deallocate(data, cap);
        
        data = tmp;
        cap = new_cap;
        head = 0;
    }

public:
    explicit Queue(std::size_t initial_cap = 0) {
        if (initial_cap > max_cap)
            throw std::length_error("Queue capacity exceeded");
        if (initial_cap) {
            cap = std::bit_ceil(initial_cap);
            data = alloc.allocate(cap);
        }
    }

    Queue(const Queue&) = delete;
    
    Queue& operator=(const Queue&) = delete;
    
    ~Queue() {
        clear();
        if (data) alloc.deallocate(data, cap);
    }

    void push(T value) {
        if (count == cap) 
            grow();
    
        std::construct_at(data + index(count), std::move(value));
        ++count;
    }
    
    void pop() noexcept {
        if (empty()) 
            return;
        
        std::destroy_at(data + head);
        head = (head + 1) & (cap - 1);
        --count;
    }
    
    T& front() noexcept { return data[head]; }
    
    const T& front() const noexcept { return data[head]; }
    
    T& back() noexcept { return data[index(count - 1)]; }
    
    const T& back() const noexcept { return data[index(count - 1)]; }
    
    bool empty() const noexcept { return count == 0; }
    
    std::size_t size() const noexcept { return count; }
    
    std::size_t capacity() const noexcept { return cap; }
    
    void clear() noexcept {
        while (!empty()) 
            pop();
        
        head = 0;
    }
    
    void print() const {
        for (std::size_t i = 0; i < count; ++i)
            std::cout << data[index(i)] << ' ';
        std::cout << '\n';
    }
};

