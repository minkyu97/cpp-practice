#pragma once

#include <cassert>
#include <concepts>
#include <exception>
#include <expected>
#include <functional>
#include <initializer_list>
#include <memory>
#include <type_traits>
#include <utility>

namespace Practice::Containers {

template <typename T, typename V>
class Expected;

namespace __expected {
template <typename T>
constexpr bool is_expected = false;

template <typename T, typename V>
constexpr bool is_expected<Expected<T, V>> = true;
} // namespace __expected

template <typename E>
class BadExpectedAccess;

template <>
class BadExpectedAccess<void> : public std::exception {
protected:
    BadExpectedAccess() noexcept {}
    BadExpectedAccess(const BadExpectedAccess&) = default;
    BadExpectedAccess(BadExpectedAccess&&) = default;
    BadExpectedAccess& operator=(const BadExpectedAccess&) = default;
    BadExpectedAccess& operator=(BadExpectedAccess&&) = default;
    ~BadExpectedAccess() = default;

public:
    [[nodiscard]] const char* what() const noexcept override {
        return "bad access to Expected without expected value";
    }
};

template <typename E>
class BadExpectedAccess : public BadExpectedAccess<void> {
public:
    explicit BadExpectedAccess(E e): error_(std::move(e)) {}

    [[nodiscard]] const E& error() const& noexcept {
        return error_;
    };
    [[nodiscard]] E& error() & noexcept {
        return error_;
    };
    [[nodiscard]] const E&& error() const&& noexcept {
        return std::move(error_);
    };
    [[nodiscard]] E&& error() && noexcept {
        return std::move(error_);
    };

private:
    E error_;
};

struct UnexpectT {
    explicit UnexpectT() = default;
};

inline constexpr UnexpectT unexpect{};

template <typename E>
class Unexpected {
public:
    using error_type = E;

    Unexpected(const Unexpected&) = default;
    Unexpected(Unexpected&&) = default;

    template <typename T>
        requires std::constructible_from<error_type, T>
    explicit Unexpected(T&& e): error_(std::forward<T>(e)) {}

    template <typename... Args>
        requires std::is_constructible_v<E, Args...>
    Unexpected(std::in_place_t, Args&&... args): error_(std::forward<Args>(args)...) {}

    [[nodiscard]] const error_type& error() const& noexcept {
        return error_;
    };
    [[nodiscard]] error_type& error() & noexcept {
        return error_;
    };
    [[nodiscard]] const error_type&& error() const&& noexcept {
        return std::move(error_);
    };
    [[nodiscard]] error_type&& error() && noexcept {
        return std::move(error_);
    };

    void swap(Unexpected& other) noexcept(std::is_nothrow_swappable_v<error_type>)
        requires std::is_swappable_v<error_type>
    {
        using std::swap;
        swap(error_, other.error_);
    }

    template <typename E_>
        requires requires(const error_type& lhs, const E_& rhs) { static_cast<bool>(lhs == rhs); }
    friend bool operator==(const Unexpected& lhs, const Unexpected<E_>& rhs) {
        return static_cast<bool>(lhs.error_ == rhs.error());
    }

    friend void swap(Unexpected& lhs, Unexpected& rhs) noexcept(noexcept(lhs.swap(rhs)))
        requires std::is_swappable_v<error_type>
    {
        lhs.swap(rhs);
    }

private:
    error_type error_;
};

template <typename V, typename E>
class Expected {
public:
    using value_type = V;
    using error_type = E;
    using unexpected_type = Unexpected<E>;

    template <typename V_>
    using rebind = Expected<V_, error_type>;

    Expected()
        requires std::is_default_constructible_v<V>
        : value_(), has_value_(true) {}

    ~Expected() {
        if (has_value_) {
            std::destroy_at(std::addressof(value_));
        } else {
            std::destroy_at(std::addressof(error_));
        }
    }

    Expected(const Expected& other) noexcept(std::is_nothrow_copy_constructible_v<V> &&
                                             std::is_nothrow_copy_constructible_v<E>)
        requires std::is_copy_constructible_v<V> && std::is_copy_constructible_v<E>
        : has_value_(other.has_value_) {
        if (has_value_) {
            std::construct_at(std::addressof(value_), other.value_);
        } else {
            std::construct_at(std::addressof(error_), other.error_);
        }
    }

    Expected(Expected&& other) noexcept(std::is_nothrow_move_constructible_v<V> &&
                                        std::is_nothrow_move_constructible_v<E>)
        requires std::is_move_constructible_v<V> && std::is_move_constructible_v<E>
        : has_value_(other.has_value_) {
        if (has_value_) {
            std::construct_at(std::addressof(value_), std::move(other.value_));
        } else {
            std::construct_at(std::addressof(error_), std::move(other.error_));
        }
    }

    template <typename V_, typename E_>
    Expected(const Expected<V_, E_>& other) noexcept(std::is_nothrow_constructible_v<V, V_> &&
                                                     std::is_nothrow_constructible_v<E, E_>)
        requires std::is_constructible_v<V, V_> && std::is_constructible_v<E, E_>
        : has_value_(other.has_value_) {
        if (has_value_) {
            std::construct_at(std::addressof(value_), other.value_);
        } else {
            std::construct_at(std::addressof(error_), other.error_);
        }
    }

    template <typename V_, typename E_>
    Expected(Expected<V_, E_>&& other) noexcept(std::is_nothrow_constructible_v<V, V_> &&
                                                std::is_nothrow_constructible_v<E, E_>)
        requires std::is_constructible_v<V, V_> && std::is_constructible_v<E, E_>
        : has_value_(other.has_value_) {
        if (has_value_) {
            std::construct_at(std::addressof(value_), std::move(other.value_));
        } else {
            std::construct_at(std::addressof(error_), std::move(other.error_));
        }
    }

    Expected& operator=(const Expected& rhs) noexcept(std::is_nothrow_copy_assignable_v<V> &&
                                                      std::is_nothrow_copy_assignable_v<E>)
        requires std::is_copy_assignable_v<V> && std::is_copy_assignable_v<E>
    {
        if (rhs.has_value_) {
            if (!has_value_) {
                std::destroy_at(std::addressof(error_));
                std::construct_at(std::addressof(value_), rhs.value_);
                has_value_ = true;
            } else {
                value_ = rhs.value_;
            }
        } else {
            if (has_value_) {
                std::destroy_at(std::addressof(value_));
                std::construct_at(std::addressof(error_), rhs.error_);
                has_value_ = false;
            } else {
                error_ = rhs.error_;
            }
        }
        return *this;
    }

    Expected& operator=(Expected&& rhs) noexcept(std::is_nothrow_move_assignable_v<V> &&
                                                 std::is_nothrow_move_assignable_v<E>)
        requires std::is_move_assignable_v<V> && std::is_move_assignable_v<E>
    {
        if (rhs.has_value_) {
            if (!has_value_) {
                std::destroy_at(std::addressof(error_));
                std::construct_at(std::addressof(value_), std::move(rhs.value_));
                has_value_ = true;
            } else {
                value_ = std::move(rhs.value_);
            }
        } else {
            if (has_value_) {
                std::destroy_at(std::addressof(value_));
                std::construct_at(std::addressof(error_), std::move(rhs.error_));
                has_value_ = false;
            } else {
                error_ = std::move(rhs.error_);
            }
        }
        return *this;
    }

    template <typename V_, typename E_>
    Expected& operator=(const Expected<V_, E_>& rhs) noexcept(std::is_nothrow_assignable_v<V, V_> &&
                                                              std::is_nothrow_assignable_v<E, E_>)
        requires std::is_assignable_v<V, V_> && std::is_assignable_v<E, E_>
    {
        if (rhs.has_value_) {
            if (!has_value_) {
                std::destroy_at(std::addressof(error_));
                std::construct_at(std::addressof(value_), rhs.value_);
                has_value_ = true;
            } else {
                value_ = rhs.value_;
            }
        } else {
            if (has_value_) {
                std::destroy_at(std::addressof(value_));
                std::construct_at(std::addressof(error_), rhs.error_);
                has_value_ = false;
            } else {
                error_ = rhs.error_;
            }
        }
        return *this;
    }

    template <typename V_, typename E_>
    Expected& operator=(Expected<V_, E_>&& rhs) noexcept(std::is_nothrow_assignable_v<V, V_> &&
                                                         std::is_nothrow_assignable_v<E, E_>)
        requires std::is_assignable_v<V, V_> && std::is_assignable_v<E, E_>
    {
        if (rhs.has_value_) {
            if (!has_value_) {
                std::destroy_at(std::addressof(error_));
                std::construct_at(std::addressof(value_), std::move(rhs.value_));
                has_value_ = true;
            } else {
                value_ = std::move(rhs.value_);
            }
        } else {
            if (has_value_) {
                std::destroy_at(std::addressof(value_));
                std::construct_at(std::addressof(error_), std::move(rhs.error_));
                has_value_ = false;
            } else {
                error_ = std::move(rhs.error_);
            }
        }
        return *this;
    }

    template <typename T>
        requires std::constructible_from<value_type, T>
    Expected(T&& v) noexcept: value_(std::forward<T>(v)), has_value_(true) {}

    template <typename... Args>
        requires std::is_constructible_v<value_type, Args...>
    Expected(Args&&... args): has_value_(true), value_(std::forward<Args>(args)...) {}

    template <typename... Args>
        requires std::is_constructible_v<value_type, Args...>
    Expected(std::in_place_t, Args&&... args)
        : has_value_(true), value_(std::forward<Args>(args)...) {}

    template <typename... Args>
        requires std::is_constructible_v<error_type, Args...>
    Expected(UnexpectT, Args&&... args): has_value_(false), error_(std::forward<Args>(args)...) {}

    template <typename... Args>
        requires std::is_constructible_v<error_type, Args...>
    Expected(std::unexpect_t, Args&&... args)
        : has_value_(false), error_(std::forward<Args>(args)...) {}

    template <typename T>
        requires std::constructible_from<error_type, T>
    Expected(const Unexpected<T>& e) noexcept: error_(e.error()), has_value_(false) {}

    template <typename T>
        requires std::constructible_from<error_type, T>
    Expected(Unexpected<T>&& e) noexcept: error_(std::move(e.error())), has_value_(false) {}

    bool has_value() const noexcept {
        return has_value_;
    }

    explicit operator bool() const noexcept {
        return has_value_;
    }

    const value_type* operator->() const noexcept {
        assert(has_value_);
        return std::addressof(value_);
    }
    value_type* operator->() noexcept {
        assert(has_value_);
        return std::addressof(value_);
    }

    [[nodiscard]] const value_type& operator*() const& noexcept {
        assert(has_value_);
        return value_;
    }
    [[nodiscard]] value_type& operator*() & noexcept {
        assert(has_value_);
        return value_;
    }
    [[nodiscard]] const value_type&& operator*() const&& noexcept {
        assert(has_value_);
        return std::move(value_);
    }
    [[nodiscard]] value_type&& operator*() && noexcept {
        assert(has_value_);
        return std::move(value_);
    }

    [[nodiscard]] const value_type& value() const& {
        if (has_value_) {
            return value_;
        }
        throw BadExpectedAccess(error_);
    };
    [[nodiscard]] value_type& value() & {
        if (has_value_) {
            return value_;
        }
        throw BadExpectedAccess(error_);
    };
    [[nodiscard]] const value_type&& value() const&& {
        if (has_value_) {
            return std::move(value_);
        }
        throw BadExpectedAccess(error_);
    };
    [[nodiscard]] value_type&& value() && {
        if (has_value_) {
            return std::move(value_);
        }
        throw BadExpectedAccess(error_);
    };

    [[nodiscard]] const error_type& error() const& noexcept {
        assert(!has_value_);
        return error_;
    };
    [[nodiscard]] error_type& error() & noexcept {
        assert(!has_value_);
        return error_;
    };
    [[nodiscard]] const error_type&& error() const&& noexcept {
        assert(!has_value_);
        return std::move(error_);
    };
    [[nodiscard]] error_type&& error() && noexcept {
        assert(!has_value_);
        return std::move(error_);
    };

    template <typename V_>
        requires std::is_copy_constructible_v<V> && std::is_convertible_v<V_, V>
    [[nodiscard]] V value_or(V_&& v) const& noexcept(std::is_nothrow_copy_constructible_v<V> &&
                                                     std::is_nothrow_convertible_v<V_, V>) {
        if (has_value_) {
            return value_;
        }
        return static_cast<V>(std::forward<V_>(v));
    }

    template <typename V_>
        requires std::is_copy_constructible_v<V> && std::is_convertible_v<V_, V>
    [[nodiscard]] V value_or(V_&& v) && noexcept(std::is_nothrow_copy_constructible_v<V> &&
                                                 std::is_nothrow_convertible_v<V_, V>) {
        if (has_value_) {
            return std::move(value_);
        }
        return static_cast<V>(std::forward<V_>(v));
    }

    template <typename Fn>
    auto and_then(Fn&& fn) const& {
        using Ret = std::remove_cvref_t<std::invoke_result_t<Fn&&, const value_type&>>;
        static_assert(__expected::is_expected<Ret>);
        if (has_value_) {
            return std::invoke(std::forward<Fn>(fn), value_);
        } else {
            return Ret(UnexpectT{}, error_);
        }
    }

    template <typename Fn>
    auto and_then(Fn&& fn) && {
        using Ret = std::remove_cvref_t<std::invoke_result_t<Fn&&, value_type&&>>;
        static_assert(__expected::is_expected<Ret>);
        if (has_value_) {
            return std::invoke(std::forward<Fn>(fn), std::move(value_));
        } else {
            return Ret(UnexpectT{}, std::move(error_));
        }
    }

    template <typename Fn>
    auto transform(Fn&& fn) const& {
        using Ret = Expected<std::remove_cvref_t<std::invoke_result_t<Fn&&, const value_type&>>,
                             error_type>;
        if (has_value_) {
            return Ret(std::invoke(std::forward<Fn>(fn), value_));
        } else {
            return Ret(UnexpectT{}, error_);
        }
    }

    template <typename Fn>
    auto transform(Fn&& fn) && {
        using Ret =
            Expected<std::remove_cvref_t<std::invoke_result_t<Fn&&, value_type&&>>, error_type>;
        if (has_value_) {
            return Ret(std::invoke(std::forward<Fn>(fn), std::move(value_)));
        } else {
            return Ret(UnexpectT{}, std::move(error_));
        }
    }

    template <typename Fn>
        requires std::is_constructible_v<value_type, value_type&>
    auto or_else(Fn&& fn) & {
        using Ret = std::remove_cvref_t<std::invoke_result_t<Fn&&, error_type&>>;
        static_assert(__expected::is_expected<Ret>);
        static_assert(std::same_as<typename Ret::value_type, value_type>);

        if (has_value_) {
            return Ret(std::in_place, value_);
        }
        return std::invoke(std::forward<Fn>(fn), error_);
    }

    template <typename Fn>
        requires std::is_constructible_v<value_type, const value_type&>
    auto or_else(Fn&& fn) const& {
        using Ret = std::remove_cvref_t<std::invoke_result_t<Fn&&, const error_type&>>;
        static_assert(__expected::is_expected<Ret>);
        static_assert(std::same_as<typename Ret::value_type, value_type>);

        if (has_value_) {
            return Ret(std::in_place, value_);
        }
        return std::invoke(std::forward<Fn>(fn), error_);
    }

    template <typename Fn>
        requires std::is_constructible_v<value_type, value_type>
    auto or_else(Fn&& fn) && {
        using Ret = std::remove_cvref_t<std::invoke_result_t<Fn&&, error_type&&>>;
        static_assert(__expected::is_expected<Ret>);
        static_assert(std::same_as<typename Ret::value_type, value_type>);

        if (has_value_) {
            return Ret(std::in_place, std::move(value_));
        }
        return std::invoke(std::forward<Fn>(fn), std::move(error_));
    }

    template <typename Fn>
        requires std::is_constructible_v<value_type, const value_type>
    auto or_else(Fn&& fn) const&& {
        using Ret = std::remove_cvref_t<std::invoke_result_t<Fn&&, const error_type&&>>;
        static_assert(__expected::is_expected<Ret>);
        static_assert(std::same_as<typename Ret::value_type, value_type>);

        if (has_value_) {
            return Ret(std::in_place, std::move(value_));
        }
        return std::invoke(std::forward<Fn>(fn), std::move(error_));
    }

    template <typename Fn>
        requires std::is_constructible_v<value_type, value_type&>
    auto transform_error(Fn&& fn) & {
        using NewError = std::remove_cv_t<std::invoke_result_t<Fn&&, error_type&>>;
        using Ret = Expected<value_type, NewError>;

        if (has_value_) {
            return Ret(std::in_place, value_);
        }
        return Ret(UnexpectT{}, std::invoke(std::forward<Fn>(fn), error_));
    }

    template <typename Fn>
        requires std::is_constructible_v<value_type, const value_type&>
    auto transform_error(Fn&& fn) const& {
        using NewError = std::remove_cv_t<std::invoke_result_t<Fn&&, const error_type&>>;
        using Ret = Expected<value_type, NewError>;

        if (has_value_) {
            return Ret(std::in_place, value_);
        }
        return Ret(UnexpectT{}, std::invoke(std::forward<Fn>(fn), error_));
    }

    template <typename Fn>
        requires std::is_constructible_v<value_type, value_type>
    auto transform_error(Fn&& fn) && {
        using NewError = std::remove_cv_t<std::invoke_result_t<Fn&&, error_type&&>>;
        using Ret = Expected<value_type, NewError>;

        if (has_value_) {
            return Ret(std::in_place, std::move(value_));
        }
        return Ret(UnexpectT{}, std::invoke(std::forward<Fn>(fn), std::move(error_)));
    }

    template <typename Fn>
        requires std::is_constructible_v<value_type, const value_type>
    auto transform_error(Fn&& fn) const&& {
        using NewError = std::remove_cv_t<std::invoke_result_t<Fn&&, const error_type&&>>;
        using Ret = Expected<value_type, NewError>;

        if (has_value_) {
            return Ret(std::in_place, std::move(value_));
        }
        return Ret(UnexpectT{}, std::invoke(std::forward<Fn>(fn), std::move(error_)));
    }

    template <typename... Args>
        requires std::is_nothrow_constructible_v<value_type, Args...>
    value_type& emplace(Args&&... args) noexcept {
        if (has_value_) {
            std::destroy_at(std::addressof(value_));
        } else {
            std::destroy_at(std::addressof(error_));
            has_value_ = true;
        }
        std::construct_at(std::addressof(value_), std::forward<Args>(args)...);
        return value_;
    }

    template <typename U, typename... Args>
        requires std::is_nothrow_constructible_v<value_type, std::initializer_list<U>&, Args...>
    value_type& emplace(std::initializer_list<U> init, Args&&... args) noexcept {
        if (has_value_) {
            std::destroy_at(std::addressof(value_));
        } else {
            std::destroy_at(std::addressof(error_));
            has_value_ = true;
        }
        std::construct_at(std::addressof(value_), init, std::forward<Args>(args)...);
        return value_;
    }

    void swap(Expected& other) {
        if (has_value_) {
            if (other.has_value_) {
                using std::swap;
                swap(value_, other.value_);
            } else {
                value_type tmp = std::move(value_);
                error_ = std::move(other.error_);
                other.value_ = std::move(tmp);
                has_value_ = false;
                other.has_value_ = true;
            }
        } else {
            if (other.has_value_) {
                value_type tmp = std::move(error_);
                value_ = std::move(other.value_);
                other.error_ = std::move(tmp);
                has_value_ = true;
                other.has_value_ = false;
            } else {
                using std::swap;
                swap(error_, other.error_);
            }
        }
    }

    template <typename V_, typename E_>
        requires(!std::is_void_v<V_>) &&
                requires(const value_type& lhs_value, const V_& rhs_value,
                         const error_type& lhs_error, const E_& rhs_error) {
                    static_cast<bool>(lhs_value == rhs_value);
                    static_cast<bool>(lhs_error == rhs_error);
                }
    friend bool operator==(const Expected& lhs, const Expected<V_, E_>& rhs) {
        if (lhs.has_value_ != rhs.has_value()) {
            return false;
        }
        if (lhs.has_value_) {
            return static_cast<bool>(lhs.value_ == *rhs);
        }
        return static_cast<bool>(lhs.error_ == rhs.error());
    }

    template <typename V_>
        requires(!__expected::is_expected<std::remove_cvref_t<V_>>) &&
                requires(const value_type& lhs, const V_& rhs) { static_cast<bool>(lhs == rhs); }
    friend bool operator==(const Expected& lhs, const V_& rhs) {
        return lhs.has_value_ && static_cast<bool>(lhs.value_ == rhs);
    }

    template <typename E_>
        requires requires(const error_type& lhs, const E_& rhs) { static_cast<bool>(lhs == rhs); }
    friend bool operator==(const Expected& lhs, const Unexpected<E_>& rhs) {
        return !lhs.has_value_ && static_cast<bool>(lhs.error_ == rhs.error());
    }

private:
    template <typename, typename>
    friend class Expected;

    union {
        value_type value_;
        error_type error_;
    };

    bool has_value_;
};

template <typename E>
class Expected<void, E> {
public:
    using value_type = void;
    using error_type = E;

    Expected(): has_value_(true) {}

    template <typename... Args>
        requires std::is_constructible_v<error_type, Args...>
    Expected(UnexpectT, Args&&... args): has_value_(false), error_(std::forward<Args>(args)...) {}

    template <typename... Args>
        requires std::is_constructible_v<error_type, Args...>
    Expected(std::unexpect_t, Args&&... args)
        : has_value_(false), error_(std::forward<Args>(args)...) {}

    template <typename T>
        requires std::constructible_from<error_type, T>
    Expected(const Unexpected<T>& e) noexcept: error_(e.error()), has_value_(false) {}

    template <typename T>
        requires std::constructible_from<error_type, T>
    Expected(Unexpected<T>&& e) noexcept: error_(std::move(e.error())), has_value_(false) {}

    ~Expected() {
        if (!has_value_) {
            std::destroy_at(std::addressof(error_));
        }
    }

    bool has_value() const noexcept {
        return has_value_;
    }

    explicit operator bool() const noexcept {
        return has_value_;
    }

    void operator*() const noexcept {
        assert(has_value_);
    }

    void value() const& {
        if (!has_value_) {
            throw BadExpectedAccess(error_);
        }
    };
    void value() && {
        if (!has_value_) {
            throw BadExpectedAccess(std::move(error_));
        }
    };

    [[nodiscard]] const error_type& error() const& noexcept {
        assert(!has_value_);
        return error_;
    };
    [[nodiscard]] error_type& error() & noexcept {
        assert(!has_value_);
        return error_;
    };
    [[nodiscard]] const error_type&& error() const&& noexcept {
        assert(!has_value_);
        return std::move(error_);
    };
    [[nodiscard]] error_type&& error() && noexcept {
        assert(!has_value_);
        return std::move(error_);
    };

    template <typename Fn>
    auto or_else(Fn&& fn) & {
        using Ret = std::remove_cvref_t<std::invoke_result_t<Fn&&, error_type&>>;
        static_assert(__expected::is_expected<Ret>);
        static_assert(std::same_as<typename Ret::value_type, void>);

        if (has_value_) {
            return Ret{};
        }
        return std::invoke(std::forward<Fn>(fn), error_);
    }

    template <typename Fn>
    auto or_else(Fn&& fn) const& {
        using Ret = std::remove_cvref_t<std::invoke_result_t<Fn&&, const error_type&>>;
        static_assert(__expected::is_expected<Ret>);
        static_assert(std::same_as<typename Ret::value_type, void>);

        if (has_value_) {
            return Ret{};
        }
        return std::invoke(std::forward<Fn>(fn), error_);
    }

    template <typename Fn>
    auto or_else(Fn&& fn) && {
        using Ret = std::remove_cvref_t<std::invoke_result_t<Fn&&, error_type&&>>;
        static_assert(__expected::is_expected<Ret>);
        static_assert(std::same_as<typename Ret::value_type, void>);

        if (has_value_) {
            return Ret{};
        }
        return std::invoke(std::forward<Fn>(fn), std::move(error_));
    }

    template <typename Fn>
    auto or_else(Fn&& fn) const&& {
        using Ret = std::remove_cvref_t<std::invoke_result_t<Fn&&, const error_type&&>>;
        static_assert(__expected::is_expected<Ret>);
        static_assert(std::same_as<typename Ret::value_type, void>);

        if (has_value_) {
            return Ret{};
        }
        return std::invoke(std::forward<Fn>(fn), std::move(error_));
    }

    template <typename Fn>
    auto transform_error(Fn&& fn) & {
        using NewError = std::remove_cv_t<std::invoke_result_t<Fn&&, error_type&>>;
        using Ret = Expected<void, NewError>;

        if (has_value_) {
            return Ret{};
        }
        return Ret(UnexpectT{}, std::invoke(std::forward<Fn>(fn), error_));
    }

    template <typename Fn>
    auto transform_error(Fn&& fn) const& {
        using NewError = std::remove_cv_t<std::invoke_result_t<Fn&&, const error_type&>>;
        using Ret = Expected<void, NewError>;

        if (has_value_) {
            return Ret{};
        }
        return Ret(UnexpectT{}, std::invoke(std::forward<Fn>(fn), error_));
    }

    template <typename Fn>
    auto transform_error(Fn&& fn) && {
        using NewError = std::remove_cv_t<std::invoke_result_t<Fn&&, error_type&&>>;
        using Ret = Expected<void, NewError>;

        if (has_value_) {
            return Ret{};
        }
        return Ret(UnexpectT{}, std::invoke(std::forward<Fn>(fn), std::move(error_)));
    }

    template <typename Fn>
    auto transform_error(Fn&& fn) const&& {
        using NewError = std::remove_cv_t<std::invoke_result_t<Fn&&, const error_type&&>>;
        using Ret = Expected<void, NewError>;

        if (has_value_) {
            return Ret{};
        }
        return Ret(UnexpectT{}, std::invoke(std::forward<Fn>(fn), std::move(error_)));
    }

    void emplace() noexcept {
        if (!has_value_) {
            std::destroy_at(std::addressof(error_));
            has_value_ = true;
        }
    }

    template <typename V_, typename E_>
        requires std::is_void_v<V_> &&
                 requires(const error_type& lhs, const E_& rhs) { static_cast<bool>(lhs == rhs); }
    friend bool operator==(const Expected& lhs, const Expected<V_, E_>& rhs) {
        if (lhs.has_value_ || rhs.has_value()) {
            return lhs.has_value_ && rhs.has_value();
        }
        return static_cast<bool>(lhs.error_ == rhs.error());
    }

    template <typename E_>
        requires requires(const error_type& lhs, const E_& rhs) { static_cast<bool>(lhs == rhs); }
    friend bool operator==(const Expected& lhs, const Unexpected<E_>& rhs) {
        return !lhs.has_value_ && static_cast<bool>(lhs.error_ == rhs.error());
    }

private:
    template <typename, typename>
    friend class Expected;

    union {
        struct {
        } value_;
        error_type error_;
    };

    bool has_value_;
};

template <typename T>
Unexpected(T) -> Unexpected<T>;
} // namespace Practice::Containers
