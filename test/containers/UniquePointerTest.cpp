#include <gtest/gtest.h>

#include <concepts>
#include <cstddef>
#include <type_traits>
#include <utility>

#include <containers/UniquePointer.h>

namespace {
template <typename ElemT, typename DeleteT = Practice::Containers::DefaultDelete<ElemT>>
using UniquePointer = Practice::Containers::UniquePointer<ElemT, DeleteT>;

struct Tracked {
    int value = 0;
    int* destruction_count = nullptr;

    ~Tracked() {
        if (destruction_count != nullptr) {
            ++*destruction_count;
        }
    }

    void set_value(int new_value) noexcept {
        value = new_value;
    }
};

struct Base {
    virtual ~Base() = default;
    int value = 0;
};

struct Derived final : Base {};

struct CountingDelete {
    int* deletion_count = nullptr;

    void operator()(Tracked* ptr) const noexcept {
        ++*deletion_count;
        delete ptr;
    }
};

using IntPointer = UniquePointer<int>;

static_assert(std::same_as<IntPointer::pointer, int*>);
static_assert(std::same_as<IntPointer::element_type, int>);
static_assert(std::same_as<IntPointer::deleter_type, Practice::Containers::DefaultDelete<int>>);
static_assert(std::is_default_constructible_v<IntPointer>);
static_assert(std::is_constructible_v<IntPointer, int*>);
static_assert(!std::is_convertible_v<int*, IntPointer>);
static_assert(!std::is_copy_constructible_v<IntPointer>);
static_assert(!std::is_copy_assignable_v<IntPointer>);
static_assert(std::is_nothrow_move_constructible_v<IntPointer>);
static_assert(std::is_move_assignable_v<IntPointer>);
static_assert(std::is_constructible_v<UniquePointer<Base>, UniquePointer<Derived>&&>);
static_assert(std::is_assignable_v<UniquePointer<Base>&, UniquePointer<Derived>&&>);

TEST(UniquePointerTest, DefaultAndNullPointersAreEmpty) {
    const IntPointer default_pointer;
    const IntPointer null_pointer{nullptr};

    EXPECT_EQ(default_pointer.get(), nullptr);
    EXPECT_FALSE(default_pointer);
    EXPECT_EQ(null_pointer.get(), nullptr);
    EXPECT_FALSE(null_pointer);
}

TEST(UniquePointerTest, RawPointerConstructionProvidesObjectAccess) {
    UniquePointer<Tracked> pointer{new Tracked{.value = 10}};

    ASSERT_NE(pointer.get(), nullptr);
    EXPECT_TRUE(pointer);
    EXPECT_EQ((*pointer).value, 10);

    pointer->set_value(20);
    EXPECT_EQ(pointer->value, 20);
}

TEST(UniquePointerTest, DestructorDeletesOwnedObjectExactlyOnce) {
    int destructions = 0;

    {
        UniquePointer<Tracked> pointer{new Tracked{.destruction_count = &destructions}};
        EXPECT_EQ(destructions, 0);
    }

    EXPECT_EQ(destructions, 1);
}

TEST(UniquePointerTest, MoveConstructionTransfersOwnership) {
    int destructions = 0;
    UniquePointer<Tracked> source{new Tracked{.value = 42, .destruction_count = &destructions}};

    UniquePointer<Tracked> destination{std::move(source)};

    EXPECT_FALSE(source);
    EXPECT_EQ(source.get(), nullptr);
    ASSERT_TRUE(destination);
    EXPECT_EQ(destination->value, 42);
    EXPECT_EQ(destructions, 0);
}

TEST(UniquePointerTest, MoveAssignmentDeletesOldObjectAndTransfersOwnership) {
    int source_destructions = 0;
    int destination_destructions = 0;
    UniquePointer<Tracked> source{
        new Tracked{.value = 42, .destruction_count = &source_destructions}};
    UniquePointer<Tracked> destination{
        new Tracked{.value = 7, .destruction_count = &destination_destructions}};

    destination = std::move(source);

    EXPECT_FALSE(source);
    ASSERT_TRUE(destination);
    EXPECT_EQ(destination->value, 42);
    EXPECT_EQ(destination_destructions, 1);
    EXPECT_EQ(source_destructions, 0);
}

TEST(UniquePointerTest, ConvertingMoveTransfersDerivedObjectToBasePointer) {
    UniquePointer<Derived> derived{new Derived};
    derived->value = 99;

    UniquePointer<Base> base{std::move(derived)};

    EXPECT_FALSE(derived);
    ASSERT_TRUE(base);
    EXPECT_EQ(base->value, 99);
}

TEST(UniquePointerTest, ConvertingMoveAssignmentTransfersDerivedObjectToBasePointer) {
    UniquePointer<Derived> derived{new Derived};
    derived->value = 99;
    UniquePointer<Base> base{new Base};

    base = std::move(derived);

    EXPECT_FALSE(derived);
    ASSERT_TRUE(base);
    EXPECT_EQ(base->value, 99);
}

TEST(UniquePointerTest, ReleaseReturnsPointerWithoutDeletingIt) {
    int destructions = 0;
    UniquePointer<Tracked> pointer{new Tracked{.destruction_count = &destructions}};

    Tracked* released = pointer.release();

    EXPECT_FALSE(pointer);
    EXPECT_EQ(pointer.get(), nullptr);
    EXPECT_NE(released, nullptr);
    EXPECT_EQ(destructions, 0);

    delete released;
    EXPECT_EQ(destructions, 1);
}

TEST(UniquePointerTest, ResetDeletesOldObjectAndOwnsReplacement) {
    int old_destructions = 0;
    int replacement_destructions = 0;
    UniquePointer<Tracked> pointer{
        new Tracked{.value = 1, .destruction_count = &old_destructions}};

    pointer.reset(new Tracked{.value = 2, .destruction_count = &replacement_destructions});

    EXPECT_EQ(old_destructions, 1);
    EXPECT_EQ(replacement_destructions, 0);
    ASSERT_TRUE(pointer);
    EXPECT_EQ(pointer->value, 2);

    pointer.reset();
    EXPECT_FALSE(pointer);
    EXPECT_EQ(replacement_destructions, 1);
}

TEST(UniquePointerTest, NullAssignmentDeletesOwnedObject) {
    int destructions = 0;
    UniquePointer<Tracked> pointer{new Tracked{.destruction_count = &destructions}};

    pointer = nullptr;

    EXPECT_FALSE(pointer);
    EXPECT_EQ(pointer.get(), nullptr);
    EXPECT_EQ(destructions, 1);
}

TEST(UniquePointerTest, SwapExchangesOwnedObjects) {
    UniquePointer<Tracked> left{new Tracked{.value = 1}};
    UniquePointer<Tracked> right{new Tracked{.value = 2}};
    Tracked* const old_left = left.get();
    Tracked* const old_right = right.get();

    left.swap(right);

    EXPECT_EQ(left.get(), old_right);
    EXPECT_EQ(right.get(), old_left);

    using std::swap;
    swap(left, right);
    EXPECT_EQ(left.get(), old_left);
    EXPECT_EQ(right.get(), old_right);
}

TEST(UniquePointerTest, CustomDeleterIsStoredAndInvoked) {
    int deletions = 0;

    {
        const UniquePointer<Tracked, CountingDelete> pointer{
            new Tracked, CountingDelete{.deletion_count = &deletions}};

        EXPECT_EQ(pointer.get_deleter().deletion_count, &deletions);
        EXPECT_EQ(deletions, 0);
    }

    EXPECT_EQ(deletions, 1);
}

TEST(UniquePointerTest, MoveAssignmentTransfersCustomDeleterState) {
    int source_deletions = 0;
    int destination_deletions = 0;

    {
        UniquePointer<Tracked, CountingDelete> source{
            new Tracked,
            CountingDelete{.deletion_count = &source_deletions}};
        UniquePointer<Tracked, CountingDelete> destination{
            new Tracked,
            CountingDelete{.deletion_count = &destination_deletions}};

        destination = std::move(source);

        EXPECT_FALSE(source);
        EXPECT_EQ(destination_deletions, 1);
        EXPECT_EQ(source_deletions, 0);
        EXPECT_EQ(destination.get_deleter().deletion_count, &source_deletions);
    }

    EXPECT_EQ(destination_deletions, 1);
    EXPECT_EQ(source_deletions, 1);
}

TEST(UniquePointerTest, EqualityComparesStoredPointers) {
    IntPointer first{new int{1}};
    IntPointer second{new int{1}};
    IntPointer first_empty;
    IntPointer second_empty;

    EXPECT_EQ(first, first);
    EXPECT_NE(first, second);
    EXPECT_EQ(first_empty, second_empty);
}

TEST(UniquePointerTest, ComparesWithNullptr) {
    IntPointer empty;
    IntPointer non_empty{new int{1}};

    EXPECT_EQ(empty, nullptr);
    EXPECT_EQ(nullptr, empty);
    EXPECT_NE(non_empty, nullptr);
    EXPECT_NE(nullptr, non_empty);
}
} // namespace
