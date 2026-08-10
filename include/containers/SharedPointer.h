#pragma once

#include <atomic>
#include <concepts>
#include <cstddef>
#include <memory>
#include <type_traits>
#include <utility>

namespace Practice::Containers {
template <typename ElemT>
class SharedPointer;

template <typename ElemT>
class EnableSharedFromThis;

template <typename ElemT, typename... Args>
    requires(!std::is_array_v<ElemT> && std::constructible_from<ElemT, Args...>)
SharedPointer<ElemT> make_shared(Args&&... args);

namespace SharedPointerDetail_ {
class ControlBlock {
public:
    void add_owner() noexcept {
        owner_count_.fetch_add(1, std::memory_order_relaxed);
    }

    bool try_add_owner() noexcept {
        long count = owner_count_.load(std::memory_order_relaxed);
        while (count != 0) {
            if (owner_count_.compare_exchange_weak(
                    count,
                    count + 1,
                    std::memory_order_acq_rel,
                    std::memory_order_relaxed)) {
                return true;
            }
        }
        return false;
    }

    void release_owner() noexcept {
        if (owner_count_.fetch_sub(1, std::memory_order_acq_rel) == 1) {
            delete this;
        }
    }

    long use_count() const noexcept {
        return owner_count_.load(std::memory_order_relaxed);
    }

protected:
    ControlBlock() noexcept = default;
    virtual ~ControlBlock() = default;

private:
    std::atomic<long> owner_count_{1};
};

template <typename ManagedT>
class PointerControlBlock final : public ControlBlock {
public:
    explicit PointerControlBlock(ManagedT* ptr) noexcept: ptr_{ptr} {}

    ~PointerControlBlock() override {
        static_assert(sizeof(ManagedT) > 0, "can't delete pointer to incomplete type");
        delete ptr_;
    }

private:
    ManagedT* ptr_;
};

template <typename ManagedT>
class InplaceControlBlock final : public ControlBlock {
public:
    template <typename... Args>
        requires std::constructible_from<ManagedT, Args...>
    explicit InplaceControlBlock(Args&&... args): value_(std::forward<Args>(args)...) {}

    ManagedT* get() noexcept {
        return std::addressof(value_);
    }

private:
    ManagedT value_;
};
} // namespace SharedPointerDetail_

template <typename ElemT>
class SharedPointer {
    static_assert(!std::is_array_v<ElemT>, "SharedPointer MVP does not support array types");

    template <typename>
    friend class SharedPointer;

    template <typename>
    friend class EnableSharedFromThis;

    template <typename ManagedT, typename... Args>
        requires(!std::is_array_v<ManagedT> && std::constructible_from<ManagedT, Args...>)
    friend SharedPointer<ManagedT> make_shared(Args&&... args);

public:
    using element_type = ElemT;
    using pointer = element_type*;

    constexpr SharedPointer() noexcept = default;

    constexpr SharedPointer(std::nullptr_t) noexcept {}

    template <typename OtherT>
        requires std::convertible_to<OtherT*, pointer>
    explicit SharedPointer(OtherT* ptr): ptr_{ptr} {
        try {
            control_ = new SharedPointerDetail_::PointerControlBlock<OtherT>{ptr};
        } catch (...) {
            delete ptr;
            throw;
        }
        initialize_enable_shared_from_this(ptr);
    }

    SharedPointer(const SharedPointer& other) noexcept: ptr_{other.ptr_}, control_{other.control_} {
        add_owner();
    }

    template <typename OtherT>
        requires std::convertible_to<OtherT*, pointer>
    SharedPointer(const SharedPointer<OtherT>& other) noexcept
        : ptr_{other.ptr_}, control_{other.control_} {
        add_owner();
    }

    SharedPointer(SharedPointer&& other) noexcept
        : ptr_{std::exchange(other.ptr_, nullptr)},
          control_{std::exchange(other.control_, nullptr)} {}

    template <typename OtherT>
        requires std::convertible_to<OtherT*, pointer>
    SharedPointer(SharedPointer<OtherT>&& other) noexcept
        : ptr_{std::exchange(other.ptr_, nullptr)},
          control_{std::exchange(other.control_, nullptr)} {}

    ~SharedPointer() {
        release_owner();
    }

    SharedPointer& operator=(const SharedPointer& other) noexcept {
        if (this != &other) {
            SharedPointer{other}.swap(*this);
        }
        return *this;
    }

    template <typename OtherT>
        requires std::convertible_to<OtherT*, pointer>
    SharedPointer& operator=(const SharedPointer<OtherT>& other) noexcept {
        SharedPointer{other}.swap(*this);
        return *this;
    }

    SharedPointer& operator=(SharedPointer&& other) noexcept {
        if (this != &other) {
            SharedPointer{std::move(other)}.swap(*this);
        }
        return *this;
    }

    template <typename OtherT>
        requires std::convertible_to<OtherT*, pointer>
    SharedPointer& operator=(SharedPointer<OtherT>&& other) noexcept {
        SharedPointer{std::move(other)}.swap(*this);
        return *this;
    }

    SharedPointer& operator=(std::nullptr_t) noexcept {
        reset();
        return *this;
    }

    void reset() noexcept {
        SharedPointer{}.swap(*this);
    }

    template <typename OtherT>
        requires std::convertible_to<OtherT*, pointer>
    void reset(OtherT* ptr) {
        SharedPointer{ptr}.swap(*this);
    }

    void swap(SharedPointer& other) noexcept {
        using std::swap;
        swap(ptr_, other.ptr_);
        swap(control_, other.control_);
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

    long use_count() const noexcept {
        return control_ == nullptr ? 0 : control_->use_count();
    }

    bool unique() const noexcept {
        return use_count() == 1;
    }

    explicit operator bool() const noexcept {
        return ptr_ != nullptr;
    }

private:
    SharedPointer(pointer ptr, SharedPointerDetail_::ControlBlock* control) noexcept
        : ptr_{ptr}, control_{control} {}

    static SharedPointer share_existing(
        pointer ptr,
        SharedPointerDetail_::ControlBlock* control) {
        if (control == nullptr || !control->try_add_owner()) {
            throw std::bad_weak_ptr{};
        }
        return SharedPointer{ptr, control};
    }

    template <typename ManagedT>
    void initialize_enable_shared_from_this(ManagedT* ptr) noexcept {
        if (ptr == nullptr) {
            return;
        }
        if constexpr (requires { enable_shared_from_this_base(control_, ptr); }) {
            auto* enable_shared = enable_shared_from_this_base(control_, ptr);
            enable_shared->accept_owner(control_);
        }
    }

    void add_owner() noexcept {
        if (control_ != nullptr) {
            control_->add_owner();
        }
    }

    void release_owner() noexcept {
        if (control_ != nullptr) {
            control_->release_owner();
        }
    }

    pointer ptr_ = nullptr;
    SharedPointerDetail_::ControlBlock* control_ = nullptr;
};

template <typename ElemT>
class EnableSharedFromThis {
    template <typename>
    friend class SharedPointer;

    friend const EnableSharedFromThis* enable_shared_from_this_base(
        SharedPointerDetail_::ControlBlock*,
        const EnableSharedFromThis* ptr) noexcept {
        return ptr;
    }

protected:
    constexpr EnableSharedFromThis() noexcept = default;

    EnableSharedFromThis(const EnableSharedFromThis&) noexcept {}

    EnableSharedFromThis& operator=(const EnableSharedFromThis&) noexcept {
        return *this;
    }

    ~EnableSharedFromThis() = default;

public:
    SharedPointer<ElemT> shared_from_this() {
        return SharedPointer<ElemT>::share_existing(static_cast<ElemT*>(this), control_);
    }

    SharedPointer<const ElemT> shared_from_this() const {
        return SharedPointer<const ElemT>::share_existing(
            static_cast<const ElemT*>(this),
            control_);
    }

private:
    void accept_owner(SharedPointerDetail_::ControlBlock* control) const noexcept {
        if (control_ == nullptr) {
            control_ = control;
        }
    }

    mutable SharedPointerDetail_::ControlBlock* control_ = nullptr;
};

template <typename ElemT, typename... Args>
    requires(!std::is_array_v<ElemT> && std::constructible_from<ElemT, Args...>)
SharedPointer<ElemT> make_shared(Args&&... args) {
    auto* control =
        new SharedPointerDetail_::InplaceControlBlock<ElemT>{std::forward<Args>(args)...};
    SharedPointer<ElemT> result{control->get(), control};
    result.initialize_enable_shared_from_this(control->get());
    return result;
}

template <typename LeftT, typename RightT>
bool operator==(const SharedPointer<LeftT>& left, const SharedPointer<RightT>& right) noexcept {
    return left.get() == right.get();
}

template <typename ElemT>
bool operator==(const SharedPointer<ElemT>& ptr, std::nullptr_t) noexcept {
    return !ptr;
}

template <typename ElemT>
bool operator==(std::nullptr_t, const SharedPointer<ElemT>& ptr) noexcept {
    return !ptr;
}

template <typename ElemT>
void swap(SharedPointer<ElemT>& left, SharedPointer<ElemT>& right) noexcept {
    left.swap(right);
}
} // namespace Practice::Containers
