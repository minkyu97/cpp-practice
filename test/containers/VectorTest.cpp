#include <gtest/gtest.h>

#include <concepts>
#include <cstddef>
#include <ranges>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

// 실제 라이브러리 헤더로 변경
#include <containers/Vector.h>

// 실제 벡터 타입으로 변경
using TestVector = Vector<int>;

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

// TestVector가 concept를 만족하지 않으면 테스트 실행 전 컴파일 단계에서 실패한다.
static_assert(
    VectorLike<TestVector>,
    "TestVector must satisfy the VectorLike concept"
);


TEST(VectorLikeTest, DefaultConstructedVectorIsEmpty)
{
    const TestVector vector;

    EXPECT_TRUE(vector.empty());
    EXPECT_EQ(vector.size(), typename TestVector::size_type{0});
}

TEST(VectorLikeTest, PushBackIncreasesSize)
{
    TestVector vector;

    vector.push_back(10);
    vector.push_back(20);

    ASSERT_EQ(vector.size(), typename TestVector::size_type{2});
    EXPECT_EQ(vector[0], 10);
    EXPECT_EQ(vector[1], 20);
}

TEST(VectorLikeTest, PushBackAcceptsRvalue)
{
    TestVector vector;
    typename TestVector::value_type value = 42;

    vector.push_back(std::move(value));

    ASSERT_EQ(vector.size(), typename TestVector::size_type{1});
    EXPECT_EQ(vector[0], 42);
}

TEST(VectorLikeTest, EmplaceBackReturnsReferenceToInsertedElement)
{
    TestVector vector;

    typename TestVector::reference inserted = vector.emplace_back(123);

    ASSERT_EQ(vector.size(), typename TestVector::size_type{1});
    EXPECT_EQ(inserted, 123);
    EXPECT_EQ(std::addressof(inserted), vector.data() + vector.size() - 1);

    inserted = 456;
    EXPECT_EQ(vector[0], 456);
}

TEST(VectorLikeTest, SubscriptProvidesMutableAccess)
{
    TestVector vector;
    vector.push_back(10);

    typename TestVector::reference element = vector[0];
    element = 99;

    EXPECT_EQ(vector[0], 99);
}

TEST(VectorLikeTest, ConstSubscriptProvidesConstAccess)
{
    TestVector vector;
    vector.push_back(10);

    const TestVector& const_vector = vector;
    typename TestVector::const_reference element = const_vector[0];

    EXPECT_EQ(element, 10);
}

TEST(VectorLikeTest, AtProvidesMutableAndConstAccess)
{
    TestVector vector;
    vector.push_back(10);

    typename TestVector::reference mutable_element = vector.at(0);
    mutable_element = 20;

    const TestVector& const_vector = vector;
    typename TestVector::const_reference const_element = const_vector.at(0);

    EXPECT_EQ(const_element, 20);
}

TEST(VectorLikeTest, AtThrowsForOutOfRangeIndex)
{
    TestVector vector;

    EXPECT_THROW(
        static_cast<void>(vector.at(0)),
        std::out_of_range
    );

    const TestVector& const_vector = vector;

    EXPECT_THROW(
        static_cast<void>(const_vector.at(0)),
        std::out_of_range
    );
}

TEST(VectorLikeTest, DataPointsToContiguousElements)
{
    TestVector vector;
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

//TEST(VectorLikeTest, IteratorsCoverAllElements)
//{
//    TestVector vector;
//    vector.push_back(10);
//    vector.push_back(20);
//    vector.push_back(30);
//
//    std::vector<int> copied(vector.begin(), vector.end());
//
//    EXPECT_EQ(copied, (std::vector<int>{10, 20, 30}));
//}

TEST(VectorLikeTest, ReservePreservesExistingElements)
{
    TestVector vector;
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
    TestVector vector;

    const typename TestVector::size_type initial_capacity = vector.capacity();

    EXPECT_GE(initial_capacity, vector.size());

    vector.reserve(100);

    EXPECT_GE(vector.capacity(), typename TestVector::size_type{100});
    EXPECT_GE(vector.capacity(), vector.size());
}

TEST(VectorLikeTest, ResizeGrowsAndShrinksVector)
{
    TestVector vector;

    vector.resize(3);

    ASSERT_EQ(vector.size(), typename TestVector::size_type{3});

    vector[0] = 10;
    vector[1] = 20;
    vector[2] = 30;

    vector.resize(1);

    ASSERT_EQ(vector.size(), typename TestVector::size_type{1});
    EXPECT_EQ(vector[0], 10);
}

TEST(VectorLikeTest, PopBackRemovesLastElement)
{
    TestVector vector;
    vector.push_back(10);
    vector.push_back(20);

    vector.pop_back();

    ASSERT_EQ(vector.size(), typename TestVector::size_type{1});
    EXPECT_EQ(vector[0], 10);
}

TEST(VectorLikeTest, ClearRemovesAllElements)
{
    TestVector vector;
    vector.push_back(10);
    vector.push_back(20);

    vector.clear();

    EXPECT_TRUE(vector.empty());
    EXPECT_EQ(vector.size(), typename TestVector::size_type{0});
}

TEST(VectorLikeTest, SizeNeverExceedsMaxSize)
{
    const TestVector vector;

    EXPECT_LE(vector.size(), vector.max_size());
}
