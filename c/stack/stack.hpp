#pragma once
#include <cstddef>
#include <iostream>
#include <memory>
#include <utility>
#include <cassert>
#include <stdexcept>
#include <type_traits>

template <class T>
class Stack {
private:
    std::allocator<T> alloc;
    T* data = nullptr;
    std::size_t count = 0, cap = 0;

    void grow() {
        using Traits = std::allocator_traits<std::allocator<T>>;

        if (cap > Traits::max_size(alloc) / 2)
            throw std::length_error("Stack capacity exceeded");

        const auto new_cap = cap ? cap * 2 : 8;
        T* tmp = alloc.allocate(new_cap);

        if (count) {
            try {
                if constexpr (std::is_nothrow_move_constructible_v<T> ||
                            !std::is_copy_constructible_v<T>)
                    std::uninitialized_move_n(data, count, tmp);
                else
                    std::uninitialized_copy_n(data, count, tmp);
            } catch (...) {
                alloc.deallocate(tmp, new_cap);
                throw;
            }

            std::destroy_n(data, count);
        }

        if (data)
            alloc.deallocate(data, cap);

        data = tmp;
        cap = new_cap;
    }
public:
    explicit Stack(std::size_t initial_cap = 0) {
        if (initial_cap) {
            cap = initial_cap;
            data = alloc.allocate(cap);
        }
    }

    Stack(const Stack&) = delete;

    Stack& operator=(const Stack&) = delete;

    ~Stack() {
        clear();

        if (data)
            alloc.deallocate(data, cap);
    }
   
    void push(const T& value) {
        if (count == cap) {
            T tmp(value);
            grow();
            std::construct_at(data + count, std::move_if_noexcept(tmp));
        } else {
            std::construct_at(data + count, value);
        }

        ++count;
    }
    
    void push(T&& value) {
        if (count == cap) {
            T tmp(std::move(value));
            grow();
            std::construct_at(data + count, std::move(tmp));
        } else {
            std::construct_at(data + count, std::move(value));
        }

        ++count;
    }

    void pop() noexcept {
        assert(count > 0);
        std::destroy_at(data + --count);    
    }

    T& top() noexcept { return data[count - 1]; }

    const T& top() const noexcept { return data[count - 1]; }

    std::size_t size() const noexcept { return count; }

    std::size_t capacity() const noexcept { return cap; }

    bool empty() const noexcept { return count == 0; }
    
    void clear() noexcept {
        if (count)
            std::destroy_n(data, count);

        count = 0;
    }
    void print() const {
        for (std::size_t i = 0; i < count; ++i)
            std::cout << data[i] << ' ';
        std::cout << '\n';
    }
};
