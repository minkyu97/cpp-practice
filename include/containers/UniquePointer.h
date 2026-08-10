#pragma once

#include <concepts>
#include <cstddef>
#include <type_traits>
#include <utility>

namespace Practice::Containers {
template <typename ElemT>
struct DefaultDelete {
    static_assert(!std::is_array_v<ElemT>, "DefaultDelete does not support array types");

    constexpr DefaultDelete() noexcept = default;

    template <typename OtherT>
        requires std::convertible_to<OtherT*, ElemT*>
    constexpr DefaultDelete(const DefaultDelete<OtherT>&) noexcept {}

    void operator()(ElemT* ptr) const {
        static_assert(sizeof(ElemT) > 0, "can't delete pointer to incomplete type");
        delete ptr;
    }
};

template <typename ElemT, typename DeleteT = DefaultDelete<ElemT>>
class UniquePointer {
    static_assert(!std::is_array_v<ElemT>, "UniquePointer does not support array types");
    static_assert(!std::is_reference_v<DeleteT>, "UniquePointer does not support reference deleters");

    template <typename, typename>
    friend class UniquePointer;

public:
    using pointer = ElemT*;
    using element_type = ElemT;
    using deleter_type = DeleteT;

    static_assert(std::invocable<deleter_type&, pointer>, "deleter must accept the stored pointer");

    constexpr UniquePointer() noexcept(std::is_nothrow_default_constructible_v<deleter_type>)
        requires std::default_initializable<deleter_type>
        : deleter_{}, ptr_{} {}

    constexpr UniquePointer(std::nullptr_t) noexcept(
        std::is_nothrow_default_constructible_v<deleter_type>)
        requires std::default_initializable<deleter_type>
        : UniquePointer{} {}

    explicit UniquePointer(pointer ptr) noexcept(std::is_nothrow_default_constructible_v<deleter_type>)
        requires std::default_initializable<deleter_type>
        : deleter_{}, ptr_{ptr} {}

    UniquePointer(pointer ptr, const deleter_type& deleter) noexcept(
        std::is_nothrow_copy_constructible_v<deleter_type>)
        requires std::constructible_from<deleter_type, const deleter_type&>
        : deleter_{deleter}, ptr_{ptr} {}

    UniquePointer(pointer ptr, deleter_type&& deleter) noexcept(
        std::is_nothrow_move_constructible_v<deleter_type>)
        requires std::constructible_from<deleter_type, deleter_type&&>
        : deleter_{std::move(deleter)}, ptr_{ptr} {}

    UniquePointer(const UniquePointer&) = delete;

    UniquePointer(UniquePointer&& other) noexcept(
        std::is_nothrow_move_constructible_v<deleter_type>)
        requires std::constructible_from<deleter_type, deleter_type&&>
        : deleter_{std::move(other.deleter_)}, ptr_{other.release()} {}

    template <typename OtherElemT, typename OtherDeleteT>
        requires std::convertible_to<OtherElemT*, pointer>
              && std::constructible_from<deleter_type, OtherDeleteT&&>
    UniquePointer(UniquePointer<OtherElemT, OtherDeleteT>&& other) noexcept(
        std::is_nothrow_constructible_v<deleter_type, OtherDeleteT&&>)
        : deleter_{std::forward<OtherDeleteT>(other.get_deleter())},
          ptr_{other.release()} {}

    ~UniquePointer() {
        reset();
    }

    UniquePointer& operator=(const UniquePointer&) = delete;

    UniquePointer& operator=(UniquePointer&& other) noexcept(
        std::is_nothrow_move_assignable_v<deleter_type>)
        requires std::is_move_assignable_v<deleter_type>
    {
        if (this != &other) {
            reset(other.release());
            deleter_ = std::move(other.deleter_);
        }
        return *this;
    }

    template <typename OtherElemT, typename OtherDeleteT>
        requires std::convertible_to<OtherElemT*, pointer>
              && std::is_assignable_v<deleter_type&, OtherDeleteT&&>
    UniquePointer& operator=(UniquePointer<OtherElemT, OtherDeleteT>&& other) noexcept(
        std::is_nothrow_assignable_v<deleter_type&, OtherDeleteT&&>) {
        reset(other.release());
        deleter_ = std::forward<OtherDeleteT>(other.get_deleter());
        return *this;
    }

    UniquePointer& operator=(std::nullptr_t) noexcept {
        reset();
        return *this;
    }

    pointer get() const noexcept {
        return ptr_;
    }

    element_type& operator*() const noexcept {
        return *ptr_;
    }

    pointer operator->() const noexcept {
        return ptr_;
    }

    explicit operator bool() const noexcept {
        return ptr_ != nullptr;
    }

    pointer release() noexcept {
        return std::exchange(ptr_, pointer{});
    }

    void reset(pointer ptr = pointer{}) noexcept {
        pointer old_ptr = std::exchange(ptr_, ptr);
        if (old_ptr != nullptr) {
            deleter_(old_ptr);
        }
    }

    void swap(UniquePointer& other) noexcept(std::is_nothrow_swappable_v<deleter_type>)
        requires std::swappable<deleter_type>
    {
        using std::swap;
        swap(ptr_, other.ptr_);
        swap(deleter_, other.deleter_);
    }

    deleter_type& get_deleter() noexcept {
        return deleter_;
    }

    const deleter_type& get_deleter() const noexcept {
        return deleter_;
    }

private:
    [[no_unique_address]] deleter_type deleter_;
    pointer ptr_;
};

template <typename LeftElemT, typename LeftDeleteT, typename RightElemT, typename RightDeleteT>
    requires requires(
        const UniquePointer<LeftElemT, LeftDeleteT>& left,
        const UniquePointer<RightElemT, RightDeleteT>& right) {
        { left.get() == right.get() } -> std::convertible_to<bool>;
    }
bool operator==(
    const UniquePointer<LeftElemT, LeftDeleteT>& left,
    const UniquePointer<RightElemT, RightDeleteT>& right) noexcept(noexcept(
    left.get() == right.get())) {
    return left.get() == right.get();
}

template <typename ElemT, typename DeleteT>
bool operator==(const UniquePointer<ElemT, DeleteT>& ptr, std::nullptr_t) noexcept {
    return !ptr;
}

template <typename ElemT, typename DeleteT>
bool operator==(std::nullptr_t, const UniquePointer<ElemT, DeleteT>& ptr) noexcept {
    return !ptr;
}

template <typename ElemT, typename DeleteT>
void swap(UniquePointer<ElemT, DeleteT>& left, UniquePointer<ElemT, DeleteT>& right) noexcept(
    noexcept(left.swap(right)))
    requires requires { left.swap(right); }
{
    left.swap(right);
}
} // namespace Practice::Containers
