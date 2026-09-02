#include "containers/Expected.h"
#include <gtest/gtest.h>

#include <concepts>
#include <cstddef>
#include <expected>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>

namespace {

// std::expected is the behavioral reference for this test suite. These aliases are
// the only lines that need to change when validating Practice::Containers::Expected.
template <typename ValueT, typename ErrorT>
// using Expected = std::expected<ValueT, ErrorT>;
using Expected = Practice::Containers::Expected<ValueT, ErrorT>;

template <typename ErrorT>
// using Unexpected = std::unexpected<ErrorT>;
using Unexpected = Practice::Containers::Unexpected<ErrorT>;

template <typename ErrorT>
using BadExpectedAccess = Practice::Containers::BadExpectedAccess<ErrorT>;

struct Record {
    int number;
    std::string text;

    Record(int number, std::string text) noexcept
        : number{number}, text{std::move(text)} {}

    friend bool operator==(const Record&, const Record&) = default;
};

struct LifetimeTracked {
    int* destruction_count;

    explicit LifetimeTracked(int* destruction_count) noexcept
        : destruction_count{destruction_count} {}

    ~LifetimeTracked() {
        ++*destruction_count;
    }
};

using IntExpected = Expected<int, std::string>;

static_assert(std::same_as<IntExpected::value_type, int>);
static_assert(std::same_as<IntExpected::error_type, std::string>);
static_assert(std::same_as<IntExpected::unexpected_type, Unexpected<std::string>>);
static_assert(std::same_as<IntExpected::rebind<long>, Expected<long, std::string>>);
static_assert(std::is_default_constructible_v<IntExpected>);
static_assert(std::is_copy_constructible_v<IntExpected>);
static_assert(std::is_move_constructible_v<IntExpected>);
static_assert(std::is_copy_assignable_v<IntExpected>);
static_assert(std::is_move_assignable_v<IntExpected>);
static_assert(std::same_as<decltype(*std::declval<IntExpected&>()), int&>);
static_assert(std::same_as<decltype(*std::declval<const IntExpected&>()), const int&>);
static_assert(std::same_as<decltype(std::declval<IntExpected&>().value()), int&>);
static_assert(
    std::same_as<decltype(std::declval<const IntExpected&>().value()), const int&>);
static_assert(std::same_as<decltype(std::declval<IntExpected&&>().value()), int&&>);
static_assert(
    std::same_as<decltype(std::declval<const IntExpected&&>().value()), const int&&>);
static_assert(std::same_as<decltype(std::declval<IntExpected&>().error()), std::string&>);
static_assert(std::same_as<
              decltype(std::declval<const IntExpected&>().error()),
              const std::string&>);

TEST(ExpectedTest, DefaultConstructionContainsValueInitializedValue) {
    const IntExpected result;

    EXPECT_TRUE(result.has_value());
    EXPECT_TRUE(result);
    EXPECT_EQ(result.value(), 0);
}

TEST(ExpectedTest, ValueConstructionStoresValue) {
    const IntExpected result{42};

    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result.value(), 42);
}

TEST(ExpectedTest, InPlaceConstructionForwardsArgumentsToValue) {
    const Expected<Record, std::string> result{
        std::in_place,
        42,
        std::string{"answer"}};

    ASSERT_TRUE(result);
    EXPECT_EQ(result->number, 42);
    EXPECT_EQ(result->text, "answer");
}

TEST(ExpectedTest, UnexpectedConstructionStoresCopiedAndMovedErrors) {
    const Unexpected<std::string> source{"copied error"};
    const IntExpected copied{source};
    const IntExpected moved{Unexpected<std::string>{"moved error"}};

    ASSERT_FALSE(copied);
    EXPECT_EQ(copied.error(), "copied error");
    ASSERT_FALSE(moved);
    EXPECT_EQ(moved.error(), "moved error");
}

TEST(ExpectedTest, UnexpectConstructionForwardsArgumentsToError) {
    const IntExpected result{std::unexpect, 5, 'x'};

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), "xxxxx");
}

TEST(ExpectedTest, ConvertingConstructionPreservesValueOrErrorState) {
    const Expected<short, const char*> value_source{short{7}};
    const Expected<short, const char*> error_source{std::unexpect, "failed"};

    const Expected<long, std::string> converted_value{value_source};
    const Expected<long, std::string> converted_error{error_source};

    ASSERT_TRUE(converted_value);
    EXPECT_EQ(converted_value.value(), 7L);
    ASSERT_FALSE(converted_error);
    EXPECT_EQ(converted_error.error(), "failed");
}

TEST(ExpectedTest, CopyConstructionPreservesActiveStateAndPayload) {
    const Expected<std::string, std::string> value_source{"value"};
    const Expected<std::string, std::string> error_source{
        Unexpected<std::string>{"error"}};

    const auto copied_value = value_source;
    const auto copied_error = error_source;

    ASSERT_TRUE(copied_value);
    EXPECT_EQ(copied_value.value(), "value");
    ASSERT_FALSE(copied_error);
    EXPECT_EQ(copied_error.error(), "error");
}

TEST(ExpectedTest, MoveConstructionSupportsMoveOnlyPayloads) {
    Expected<std::unique_ptr<int>, std::string> source{
        std::in_place,
        std::make_unique<int>(42)};

    Expected<std::unique_ptr<int>, std::string> destination{std::move(source)};

    ASSERT_TRUE(destination);
    ASSERT_NE(destination->get(), nullptr);
    EXPECT_EQ(**destination, 42);
}

TEST(ExpectedTest, DereferenceAndArrowProvideMutableAndConstValueAccess) {
    Expected<Record, std::string> result{
        std::in_place,
        1,
        std::string{"before"}};

    result->number = 2;
    (*result).text = "after";

    const auto& const_result = result;
    EXPECT_EQ(const_result->number, 2);
    EXPECT_EQ((*const_result).text, "after");
}

TEST(ExpectedTest, ValueAndErrorObserversProvideMutableAccess) {
    IntExpected value_result{1};
    IntExpected error_result{Unexpected<std::string>{"old error"}};

    value_result.value() = 2;
    error_result.error() = "new error";

    EXPECT_EQ(value_result.value(), 2);
    EXPECT_EQ(error_result.error(), "new error");
}

TEST(ExpectedTest, ValueThrowsBadExpectedAccessContainingError) {
    const IntExpected result{Unexpected<std::string>{"failure"}};

    EXPECT_THROW(static_cast<void>(result.value()), BadExpectedAccess<std::string>);
}

TEST(ExpectedTest, ValueOrReturnsStoredValueOrFallback) {
    const Expected<std::string, int> value_result{"stored"};
    const Expected<std::string, int> error_result{Unexpected<int>{404}};

    EXPECT_EQ(value_result.value_or("fallback"), "stored");
    EXPECT_EQ(error_result.value_or("fallback"), "fallback");
}

TEST(ExpectedTest, ValueAssignmentReplacesErrorState) {
    IntExpected result{Unexpected<std::string>{"failure"}};

    result = 42;

    ASSERT_TRUE(result);
    EXPECT_EQ(result.value(), 42);
}

TEST(ExpectedTest, UnexpectedAssignmentReplacesValueState) {
    IntExpected result{42};

    result = Unexpected<std::string>{"failure"};

    ASSERT_FALSE(result);
    EXPECT_EQ(result.error(), "failure");
}

TEST(ExpectedTest, CopyAssignmentHandlesBothStateTransitions) {
    Expected<std::string, std::string> destination{"old value"};
    const Expected<std::string, std::string> error_source{
        Unexpected<std::string>{"new error"}};

    destination = error_source;

    ASSERT_FALSE(destination);
    EXPECT_EQ(destination.error(), "new error");

    const Expected<std::string, std::string> value_source{"new value"};
    destination = value_source;

    ASSERT_TRUE(destination);
    EXPECT_EQ(destination.value(), "new value");
}

TEST(ExpectedTest, MoveAssignmentSupportsMoveOnlyValueAndErrorTypes) {
    using MoveOnlyExpected = Expected<std::unique_ptr<int>, std::unique_ptr<int>>;

    MoveOnlyExpected destination{Unexpected<std::unique_ptr<int>>{
        std::make_unique<int>(1)}};
    MoveOnlyExpected source{std::in_place, std::make_unique<int>(42)};

    destination = std::move(source);

    ASSERT_TRUE(destination);
    ASSERT_NE(destination->get(), nullptr);
    EXPECT_EQ(**destination, 42);
}

TEST(ExpectedTest, EmplaceReplacesErrorAndReturnsStoredValueReference) {
    Expected<Record, std::string> result{Unexpected<std::string>{"failure"}};

    Record& inserted = result.emplace(42, std::string{"created"});

    ASSERT_TRUE(result);
    EXPECT_EQ(std::addressof(inserted), std::addressof(result.value()));
    EXPECT_EQ(inserted, (Record{42, "created"}));
}

TEST(ExpectedTest, SwapExchangesDifferentStatesAndPayloads) {
    Expected<std::string, std::string> value_result{"value"};
    Expected<std::string, std::string> error_result{Unexpected<std::string>{"error"}};

    value_result.swap(error_result);

    ASSERT_FALSE(value_result);
    EXPECT_EQ(value_result.error(), "error");
    ASSERT_TRUE(error_result);
    EXPECT_EQ(error_result.value(), "value");

    using std::swap;
    swap(value_result, error_result);
    EXPECT_TRUE(value_result);
    EXPECT_FALSE(error_result);
}

TEST(ExpectedTest, EqualityComparesStateAndActivePayload) {
    const IntExpected value{42};
    const IntExpected same_value{42};
    const IntExpected different_value{7};
    const IntExpected error{Unexpected<std::string>{"failure"}};
    const IntExpected same_error{Unexpected<std::string>{"failure"}};

    EXPECT_EQ(value, same_value);
    EXPECT_NE(value, different_value);
    EXPECT_NE(value, error);
    EXPECT_EQ(error, same_error);
    EXPECT_EQ(value, 42);
    EXPECT_EQ(error, Unexpected<std::string>{"failure"});
}

TEST(ExpectedTest, AndThenChainsValuesAndPropagatesErrors) {
    const IntExpected value{21};
    const IntExpected error{Unexpected<std::string>{"failure"}};
    int invocation_count = 0;
    const auto double_value = [&invocation_count](int number) -> IntExpected {
        ++invocation_count;
        return number * 2;
    };

    const auto chained_value = value.and_then(double_value);
    const auto chained_error = error.and_then(double_value);

    ASSERT_TRUE(chained_value);
    EXPECT_EQ(chained_value.value(), 42);
    ASSERT_FALSE(chained_error);
    EXPECT_EQ(chained_error.error(), "failure");
    EXPECT_EQ(invocation_count, 1);
}

TEST(ExpectedTest, TransformMapsValuesAndPropagatesErrors) {
    const IntExpected value{42};
    const IntExpected error{Unexpected<std::string>{"failure"}};
    int invocation_count = 0;
    const auto stringify = [&invocation_count](int number) {
        ++invocation_count;
        return std::to_string(number);
    };

    const auto mapped_value = value.transform(stringify);
    const auto mapped_error = error.transform(stringify);

    static_assert(std::same_as<
                  std::remove_cvref_t<decltype(mapped_value)>,
                  Expected<std::string, std::string>>);
    ASSERT_TRUE(mapped_value);
    EXPECT_EQ(mapped_value.value(), "42");
    ASSERT_FALSE(mapped_error);
    EXPECT_EQ(mapped_error.error(), "failure");
    EXPECT_EQ(invocation_count, 1);
}

TEST(ExpectedTest, OrElseHandlesErrorsAndPropagatesValues) {
    const IntExpected value{42};
    const IntExpected error{Unexpected<std::string>{"failure"}};
    int invocation_count = 0;
    const auto error_length = [&invocation_count](const std::string& message) {
        ++invocation_count;
        return Expected<int, std::size_t>{std::unexpect, message.size()};
    };

    const auto propagated_value = value.or_else(error_length);
    const auto handled_error = error.or_else(error_length);

    ASSERT_TRUE(propagated_value);
    EXPECT_EQ(propagated_value.value(), 42);
    ASSERT_FALSE(handled_error);
    EXPECT_EQ(handled_error.error(), 7U);
    EXPECT_EQ(invocation_count, 1);
}

TEST(ExpectedTest, TransformErrorMapsErrorsAndPropagatesValues) {
    const IntExpected value{42};
    const IntExpected error{Unexpected<std::string>{"failure"}};
    int invocation_count = 0;
    const auto error_length = [&invocation_count](const std::string& message) {
        ++invocation_count;
        return message.size();
    };

    const auto propagated_value = value.transform_error(error_length);
    const auto mapped_error = error.transform_error(error_length);

    ASSERT_TRUE(propagated_value);
    EXPECT_EQ(propagated_value.value(), 42);
    ASSERT_FALSE(mapped_error);
    EXPECT_EQ(mapped_error.error(), 7U);
    EXPECT_EQ(invocation_count, 1);
}

TEST(ExpectedTest, VoidExpectedRepresentsSuccessAndFailure) {
    Expected<void, std::string> success;
    Expected<void, std::string> failure{std::unexpect, "failure"};

    ASSERT_TRUE(success);
    EXPECT_NO_THROW(success.value());
    success.emplace();

    ASSERT_FALSE(failure);
    EXPECT_EQ(failure.error(), "failure");
    EXPECT_THROW(failure.value(), BadExpectedAccess<std::string>);
}

TEST(ExpectedTest, DestroysOnlyTheActiveValueOrError) {
    int value_destructions = 0;
    int error_destructions = 0;

    {
        Expected<LifetimeTracked, LifetimeTracked> result{
            std::in_place,
            &value_destructions};
        EXPECT_TRUE(result);
    }

    EXPECT_EQ(value_destructions, 1);
    EXPECT_EQ(error_destructions, 0);

    {
        Expected<LifetimeTracked, LifetimeTracked> result{
            std::unexpect,
            &error_destructions};
        EXPECT_FALSE(result);
    }

    EXPECT_EQ(value_destructions, 1);
    EXPECT_EQ(error_destructions, 1);
}

TEST(UnexpectedTest, StoresExposesComparesAndSwapsErrors) {
    Unexpected<std::string> first{"first"};
    Unexpected<std::string> second{std::in_place, 3, 'x'};

    first.error() = "changed";
    EXPECT_EQ(first.error(), "changed");
    EXPECT_EQ(second.error(), "xxx");
    EXPECT_NE(first, second);

    first.swap(second);

    EXPECT_EQ(first, Unexpected<std::string>{"xxx"});
    EXPECT_EQ(second, Unexpected<std::string>{"changed"});
}

} // namespace
