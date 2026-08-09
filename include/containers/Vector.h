#pragma once

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <format>
#include <limits>
#include <memory>
#include <new>
#include <stdexcept>
#include <utility>

namespace Practice::Containers {
template <typename ValueT>
class Vector {
public:
    using value_type = ValueT;
    using size_type = std::size_t;
    using reference = ValueT&;
    using const_reference = const ValueT&;
    using iterator = ValueT*;
    using const_iterator = const ValueT*;
    using pointer = ValueT*;
    using const_pointer = const ValueT*;

    Vector(): capacity_{0}, size_{0}, data_{nullptr} {}

    explicit Vector(size_type count, const value_type& value = value_type{}): Vector{} {
        reserve(count);

        while (size_ < count) {
            std::construct_at(data() + size_, value);
            ++size_;
        }
    }

    Vector(const Vector<value_type>& other): Vector{} {
        reserve(other.size());

        while (size_ != other.size_) {
            std::construct_at(data() + size_, other[size_]);
            ++size_;
        }
    }

    Vector(Vector<value_type>&& other) noexcept
        : capacity_(std::exchange(other.capacity_, 0)), size_{std::exchange(other.size_, 0)},
          data_{std::exchange(other.data_, nullptr)} {}

    Vector<value_type>& operator=(const Vector<value_type>& other) {
        if (this == &other) {
            return *this;
        }
        Vector<value_type> temp{std::move(other)};
        (*this) = std::move(temp);
        return *this;
    }

    Vector<value_type>& operator=(Vector<value_type>&& other) noexcept {
        if (this == &other) {
            return *this;
        }
        Vector<value_type> temp{std::move(other)};
        std::swap(capacity_, temp.capacity_);
        std::swap(size_, temp.size_);
        std::swap(data_, temp.data_);
        return *this;
    }

    ~Vector() {
        clear();

        if (data_ != nullptr) {
            ::operator delete(data_, std::align_val_t{alignof(value_type)});
        }
    }

    // Element access
    //{ v[n]      } -> std::same_as<typename V::reference>;
    reference operator[](size_type index) {
        return const_cast<reference>(const_this()->operator[](index));
    }

    //{ cv[n]     } -> std::same_as<typename V::const_reference>;
    const_reference operator[](size_type index) const {
        return data()[index];
    }

    //{ v.at(n)   } -> std::same_as<typename V::reference>;
    reference at(size_type index) {
        return const_cast<reference>(const_this()->at(index));
    }

    //{ cv.at(n)  } -> std::same_as<typename V::const_reference>;
    const_reference at(size_type index) const {
        if (index >= size_) {
            throw std::out_of_range("index out of range");
        }
        return data()[index];
    }

    //{ v.data()  } -> std::same_as<typename V::pointer>;
    pointer data() noexcept {
        return static_cast<value_type*>(data_);
    }

    const_pointer data() const noexcept {
        return static_cast<const value_type*>(data_);
    }

    // Capacity
    //{ cv.empty()    } -> std::same_as<bool>;
    bool empty() const noexcept {
        return size_ == 0;
    }

    //{ cv.size()     } -> std::same_as<typename V::size_type>;
    size_type size() const noexcept {
        return size_;
    }

    //{ cv.max_size() } -> std::same_as<typename V::size_type>;
    size_type max_size() const noexcept {
        return std::numeric_limits<std::ptrdiff_t>::max() / sizeof(value_type);
    }

    //{ cv.capacity() } -> std::same_as<typename V::size_type>;
    size_type capacity() const noexcept {
        return capacity_;
    }

    //{ v.reserve(n)  } -> std::same_as<void>;
    void reserve(size_type new_cap) {
        if (new_cap <= capacity_) return;
        if (new_cap > max_size()) {
            throw std::length_error(std::format(
                "the requested capacity {} must be smaller than max_size {}", new_cap, max_size()));
        }

        pointer newData = static_cast<value_type*>(
            ::operator new(new_cap * sizeof(value_type), std::align_val_t{alignof(value_type)}));
        size_type constructed = 0;

        try {
            while (constructed < size_) {
                std::construct_at(newData + constructed,
                                  std::move_if_noexcept(data()[constructed]));
                ++constructed;
            }
        } catch (...) {
            while (constructed > 0) {
                std::destroy_at(newData + --constructed);
            }

            ::operator delete(newData, std::align_val_t{alignof(value_type)});

            throw;
        }

        while (constructed > 0) {
            std::destroy_at(newData + --constructed);
        }

        ::operator delete(data_, std::align_val_t{alignof(value_type)});
        data_ = newData;
        capacity_ = new_cap;
    }

    // Modifiers
    //{ v.push_back(t)            };  // const value_type&
    void push_back(const value_type& value) {
        emplace_back(value);
    }

    //{ v.push_back(std::move(t)) };  // value_type&&
    void push_back(value_type&& value) {
        emplace_back(std::move(value));
    }

    //{ v.emplace_back(t) } -> std::same_as<typename V::reference>;
    template <typename... Args>
        requires std::constructible_from<value_type, Args...>
    reference emplace_back(Args&&... args) {
        if (capacity_ == size_) {
            value_type temp{std::forward<Args>(args)...};
            reserve(capacity_ == 0 ? 1 : capacity_ * 2);
            std::construct_at(data() + size_, std::move(temp));
        } else {
            std::construct_at(data() + size_, std::forward<Args>(args)...);
        }
        return data()[size_++];
    }

    //{ v.pop_back()      } -> std::same_as<void>;
    void pop_back() {
        std::destroy_at(data() + --size_);
    }

    //{ v.clear()         } -> std::same_as<void>;
    void clear() noexcept {
        while (size_ > 0) {
            std::destroy_at(data() + --size_);
        }
    }

    //{ v.resize(n)       } -> std::same_as<void>;
    void resize(size_type sz) {
        if (sz == size_) return;
        if (sz < size_) {
            while (size_ != sz) {
                std::destroy_at(data() + --size_);
            }
        } else {
            reserve(sz);
            while (size_ != sz) {
                std::construct_at(data() + size_);
                ++size_;
            }
        }
    }

private:
    const Vector<value_type>* const_this() {
        return &std::as_const(*this);
    }

    size_type capacity_;
    size_type size_;
    void* data_;
};
} // namespace Practice::Containers