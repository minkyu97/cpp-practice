#include <gtest/gtest.h>

#include <concepts>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <containers/Vector.h>

template<typename T>
// using TestVector = std::vector<T>;
using TestVector = Vector<T>;

namespace test_support
{

class CountedValue
{
  public:
    static inline int live = 0;
    // = -1: infinity, >=0: remaining copy constructor budget (throw error if 0)
    static inline int copy_budget = -1;

    explicit CountedValue(int value = 0) : value_{value} { ++live; }

    CountedValue(const CountedValue& other) : value_{other.value_}
    {
        if (copy_budget == 0) {
            throw std::runtime_error("copy budget exhausted");
        }
        if (copy_budget > 0) {
            --copy_budget;
        }
        ++live;
    }

    CountedValue(CountedValue&& other) noexcept : value_{other.value_} { ++live; }

    CountedValue& operator=(const CountedValue&) = default;
    CountedValue& operator=(CountedValue&&) = default;

    ~CountedValue() { --live; }

    int value() const noexcept { return value_; }

  private:
    int value_;
};

// This class can throw an error in move constructor
class ThrowingMove
{
  public:
    static inline int live = 0;
    static inline int move_budget = -1;

    explicit ThrowingMove(int value = 0) : value_{value} { ++live; }

    ThrowingMove(const ThrowingMove& other) : value_{other.value_} { ++live; }

    ThrowingMove(ThrowingMove&& other) : value_{other.value_}
    {
        if (move_budget == 0) {
            throw std::runtime_error("move budget exhausted");
        }
        if (move_budget > 0) {
            --move_budget;
        }
        ++live;
    }

    ~ThrowingMove() { --live; }

    int value() const noexcept { return value_; }

  private:
    int value_;
};

} // namespace test_support

template <typename V>
concept VectorLike =
//    std::ranges::contiguous_range<V> &&
//    std::ranges::sized_range<V> &&

    requires {
        typename V::value_type;
        typename V::size_type;
        typename V::reference;
        typename V::const_reference;
        typename V::iterator;
        typename V::const_iterator;
        typename V::pointer;
    } &&

    requires(
        V v,
        const V cv,
        typename V::size_type n,
        typename V::value_type t
    ) {
        // Element access
        { v[n] }     -> std::same_as<typename V::reference>;
        { cv[n] }    -> std::same_as<typename V::const_reference>;
        { v.at(n) }  -> std::same_as<typename V::reference>;
        { cv.at(n) } -> std::same_as<typename V::const_reference>;
        { v.data() } -> std::same_as<typename V::pointer>;

        // Capacity
        { cv.empty() }    -> std::same_as<bool>;
        { cv.size() }     -> std::same_as<typename V::size_type>;
        { cv.max_size() } -> std::same_as<typename V::size_type>;
        { cv.capacity() }        -> std::same_as<typename V::size_type>;
        { v.reserve(n) }  -> std::same_as<void>;

        // Modifiers
        { v.push_back(t) }            -> std::same_as<void>;
        { v.push_back(std::move(t)) } -> std::same_as<void>;
        { v.emplace_back(t) }         -> std::same_as<typename V::reference>;
        { v.pop_back() }              -> std::same_as<void>;
        { v.clear() }                 -> std::same_as<void>;
        { v.resize(n) }               -> std::same_as<void>;
    };

// Fail to compile if TestVector doesn't meet the concept
static_assert(
    VectorLike<TestVector<int>>,
    "TestVector<int> must satisfy the VectorLike concept"
);

TEST(VectorLikeTest, DefaultConstructedVectorIsEmpty)
{
    const TestVector<int> vector;

    EXPECT_TRUE(vector.empty());
    EXPECT_EQ(vector.size(), typename TestVector<int>::size_type{0});
}

TEST(VectorLikeTest, PushBackIncreasesSize)
{
    TestVector<int> vector;

    vector.push_back(10);
    vector.push_back(20);

    ASSERT_EQ(vector.size(), typename TestVector<int>::size_type{2});
    EXPECT_EQ(vector[0], 10);
    EXPECT_EQ(vector[1], 20);
}

TEST(VectorLikeTest, PushBackAcceptsRvalue)
{
    TestVector<int> vector;
    typename TestVector<int>::value_type value = 42;

    vector.push_back(std::move(value));

    ASSERT_EQ(vector.size(), typename TestVector<int>::size_type{1});
    EXPECT_EQ(vector[0], 42);
}

TEST(VectorLikeTest, EmplaceBackReturnsReferenceToInsertedElement)
{
    TestVector<int> vector;

    typename TestVector<int>::reference inserted = vector.emplace_back(123);

    ASSERT_EQ(vector.size(), typename TestVector<int>::size_type{1});
    EXPECT_EQ(inserted, 123);
    EXPECT_EQ(std::addressof(inserted), vector.data() + vector.size() - 1);

    inserted = 456;
    EXPECT_EQ(vector[0], 456);
}

TEST(VectorLikeTest, SubscriptProvidesMutableAccess)
{
    TestVector<int> vector;
    vector.push_back(10);

    typename TestVector<int>::reference element = vector[0];
    element = 99;

    EXPECT_EQ(vector[0], 99);
}

TEST(VectorLikeTest, ConstSubscriptProvidesConstAccess)
{
    TestVector<int> vector;
    vector.push_back(10);

    const TestVector<int>& const_vector = vector;
    typename TestVector<int>::const_reference element = const_vector[0];

    EXPECT_EQ(element, 10);
}

TEST(VectorLikeTest, AtProvidesMutableAndConstAccess)
{
    TestVector<int> vector;
    vector.push_back(10);

    typename TestVector<int>::reference mutable_element = vector.at(0);
    mutable_element = 20;

    const TestVector<int>& const_vector = vector;
    typename TestVector<int>::const_reference const_element = const_vector.at(0);

    EXPECT_EQ(const_element, 20);
}

TEST(VectorLikeTest, AtThrowsForOutOfRangeIndex)
{
    TestVector<int> vector;

    EXPECT_THROW(
        static_cast<void>(vector.at(0)),
        std::out_of_range
    );

    const TestVector<int>& const_vector = vector;

    EXPECT_THROW(
        static_cast<void>(const_vector.at(0)),
        std::out_of_range
    );
}

TEST(VectorLikeTest, DataPointsToContiguousElements)
{
    TestVector<int> vector;
    vector.push_back(10);
    vector.push_back(20);
    vector.push_back(30);

    ASSERT_NE(vector.data(), nullptr);

    EXPECT_EQ(vector.data()[0], 10);
    EXPECT_EQ(vector.data()[1], 20);
    EXPECT_EQ(vector.data()[2], 30);

    EXPECT_EQ(std::addressof(vector[0]), vector.data());
    EXPECT_EQ(std::addressof(vector[1]), vector.data() + 1);
    EXPECT_EQ(std::addressof(vector[2]), vector.data() + 2);
}

TEST(VectorLikeTest, ReservePreservesExistingElements)
{
    TestVector<int> vector;
    vector.push_back(10);
    vector.push_back(20);

    const auto old_size = vector.size();

    vector.reserve(100);

    EXPECT_EQ(vector.size(), old_size);
    EXPECT_EQ(vector[0], 10);
    EXPECT_EQ(vector[1], 20);
}

TEST(VectorLikeTest, AReturnsAValidCapacityValue)
{
    TestVector<int> vector;

    const typename TestVector<int>::size_type initial_capacity = vector.capacity();

    EXPECT_GE(initial_capacity, vector.size());

    vector.reserve(100);

    EXPECT_GE(vector.capacity(), typename TestVector<int>::size_type{100});
    EXPECT_GE(vector.capacity(), vector.size());
}

TEST(VectorLikeTest, ResizeGrowsAndShrinksVector)
{
    TestVector<int> vector;

    vector.resize(3);

    ASSERT_EQ(vector.size(), typename TestVector<int>::size_type{3});

    vector[0] = 10;
    vector[1] = 20;
    vector[2] = 30;

    vector.resize(1);

    ASSERT_EQ(vector.size(), typename TestVector<int>::size_type{1});
    EXPECT_EQ(vector[0], 10);
}

TEST(VectorLikeTest, PopBackRemovesLastElement)
{
    TestVector<int> vector;
    vector.push_back(10);
    vector.push_back(20);

    vector.pop_back();

    ASSERT_EQ(vector.size(), typename TestVector<int>::size_type{1});
    EXPECT_EQ(vector[0], 10);
}

TEST(VectorLikeTest, ClearRemovesAllElements)
{
    TestVector<int> vector;
    vector.push_back(10);
    vector.push_back(20);

    vector.clear();

    EXPECT_TRUE(vector.empty());
    EXPECT_EQ(vector.size(), typename TestVector<int>::size_type{0});
}

TEST(VectorLikeTest, SizeNeverExceedsMaxSize)
{
    const TestVector<int> vector;

    EXPECT_LE(vector.size(), vector.max_size());
}

TEST(VectorSafetyTest, FillConstructorDestroysOnlyConstructedElementsWhenCopyThrows)
{
    using test_support::CountedValue;

    const CountedValue prototype{7};
    const int baseline = CountedValue::live;

    CountedValue::copy_budget = 2;
    EXPECT_THROW({ TestVector<CountedValue> vector(5, prototype); }, std::runtime_error);
    CountedValue::copy_budget = -1;

    EXPECT_EQ(CountedValue::live, baseline);
}

TEST(VectorSafetyTest, ReserveIsStronglyExceptionSafeWhenElementIsCopyable)
{
    using test_support::ThrowingMove;

    TestVector<ThrowingMove> vector;
    vector.reserve(4);
    for (int i = 0; i < 4; ++i) {
        vector.emplace_back(i);
    }

    ThrowingMove::move_budget = 2;
    const bool threw = [&vector] {
        try {
            vector.reserve(16);
            return false;
        } catch (const std::exception&) {
            return true;
        }
    }();
    ThrowingMove::move_budget = -1;

    ASSERT_FALSE(threw) << "If move contructor can throw an error, reserve() should use copy constructor";

    ASSERT_EQ(vector.size(), typename TestVector<ThrowingMove>::size_type{4});
    for (int i = 0; i < 4; ++i) {
        EXPECT_EQ(vector[static_cast<std::size_t>(i)].value(), i);
    }
}

TEST(VectorSafetyTest, PushBackAcceptsReferenceToItsOwnElement)
{
    TestVector<int> vector;
    vector.push_back(11);
    vector.push_back(22);

    ASSERT_EQ(vector.capacity(), vector.size());

    vector.push_back(vector[0]);

    ASSERT_EQ(vector.size(), typename TestVector<int>::size_type{3});
    EXPECT_EQ(vector[0], 11);
    EXPECT_EQ(vector[1], 22);
    EXPECT_EQ(vector[2], 11) << "Tried to read a buffer which is invalidated after reallocation";
}

TEST(VectorSafetyTest, EmplaceBackAcceptsReferenceToItsOwnElement)
{
    TestVector<int> vector;
    vector.push_back(11);
    vector.push_back(22);

    ASSERT_EQ(vector.capacity(), vector.size());

    vector.emplace_back(vector[1]);

    ASSERT_EQ(vector.size(), typename TestVector<int>::size_type{3});
    EXPECT_EQ(vector[2], 22) << "Tried to read a buffer which is invalidated after reallocation";
}

TEST(VectorContractTest, SizeConstructorIsExplicit)
{
    EXPECT_TRUE((std::is_constructible_v<TestVector<int>, typename TestVector<int>::size_type>));
    EXPECT_FALSE((std::is_convertible_v<typename TestVector<int>::size_type, TestVector<int>>));
}

TEST(VectorContractTest, MoveOperationsAreNoexcept)
{
    EXPECT_TRUE(std::is_nothrow_move_constructible_v<TestVector<int>>);
    EXPECT_TRUE(std::is_nothrow_move_assignable_v<TestVector<int>>);
}

TEST(VectorContractTest, MaxSizeFitsInPtrdiff)
{
    const TestVector<int> vector;

    const auto limit = static_cast<typename TestVector<int>::size_type>(
                           std::numeric_limits<std::ptrdiff_t>::max()) /
                       sizeof(typename TestVector<int>::value_type);

    EXPECT_LE(vector.max_size(), limit);
}
