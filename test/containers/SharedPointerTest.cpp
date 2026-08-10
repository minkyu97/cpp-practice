#include <gtest/gtest.h>

#include <concepts>
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>

#include <containers/SharedPointer.h>

namespace {
template <typename ElemT>
using SharedPointer = Practice::Containers::SharedPointer<ElemT>;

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
    int value = 0;
};

struct Derived final : Base {
    int* destruction_count = nullptr;

    ~Derived() {
        if (destruction_count != nullptr) {
            ++*destruction_count;
        }
    }
};

struct ConstructedValue {
    int number;
    std::string text;

    ConstructedValue(int number, std::string text): number{number}, text{std::move(text)} {}
};

struct MoveOnlyValue {
    std::unique_ptr<int> value;

    explicit MoveOnlyValue(std::unique_ptr<int> value): value{std::move(value)} {}
};

struct AllocationTracked {
    static inline int separate_object_allocations = 0;
    static inline int destructions = 0;

    int value;

    explicit AllocationTracked(int value): value{value} {}

    ~AllocationTracked() {
        ++destructions;
    }

    static void* operator new(std::size_t size) {
        ++separate_object_allocations;
        return ::operator new(size);
    }

    static void operator delete(void* ptr) noexcept {
        ::operator delete(ptr);
    }
};

struct ThrowingValue {
    ThrowingValue() {
        throw std::runtime_error{"construction failed"};
    }
};

struct SelfShared : Practice::Containers::EnableSharedFromThis<SelfShared> {
    int value = 0;
    int* destruction_count = nullptr;

    ~SelfShared() {
        if (destruction_count != nullptr) {
            ++*destruction_count;
        }
    }
};

struct SelfSharedBase {
    int value = 0;
};

struct DerivedSelfShared final
    : SelfSharedBase,
      Practice::Containers::EnableSharedFromThis<DerivedSelfShared> {};

struct InheritedSelfSharedBase
    : Practice::Containers::EnableSharedFromThis<InheritedSelfSharedBase> {
    int value = 0;
};

struct InheritedSelfSharedDerived final : InheritedSelfSharedBase {};

using IntPointer = SharedPointer<int>;

static_assert(std::same_as<IntPointer::pointer, int*>);
static_assert(std::same_as<IntPointer::element_type, int>);
static_assert(std::is_default_constructible_v<IntPointer>);
static_assert(std::is_constructible_v<IntPointer, int*>);
static_assert(!std::is_convertible_v<int*, IntPointer>);
static_assert(std::is_nothrow_copy_constructible_v<IntPointer>);
static_assert(std::is_nothrow_move_constructible_v<IntPointer>);
static_assert(std::is_copy_assignable_v<IntPointer>);
static_assert(std::is_move_assignable_v<IntPointer>);
static_assert(std::is_constructible_v<SharedPointer<Base>, const SharedPointer<Derived>&>);
static_assert(std::is_constructible_v<SharedPointer<Base>, SharedPointer<Derived>&&>);
static_assert(std::is_assignable_v<SharedPointer<Base>&, const SharedPointer<Derived>&>);
static_assert(std::is_assignable_v<SharedPointer<Base>&, SharedPointer<Derived>&&>);
static_assert(std::same_as<decltype(Practice::Containers::make_shared<int>(42)), SharedPointer<int>>);
static_assert(std::same_as<
              decltype(std::declval<SelfShared&>().shared_from_this()),
              SharedPointer<SelfShared>>);
static_assert(std::same_as<
              decltype(std::declval<const SelfShared&>().shared_from_this()),
              SharedPointer<const SelfShared>>);

TEST(SharedPointerTest, DefaultAndNullPointersAreEmpty) {
    const IntPointer default_pointer;
    const IntPointer null_pointer{nullptr};

    EXPECT_EQ(default_pointer.get(), nullptr);
    EXPECT_FALSE(default_pointer);
    EXPECT_EQ(default_pointer.use_count(), 0);
    EXPECT_EQ(null_pointer.get(), nullptr);
    EXPECT_FALSE(null_pointer);
    EXPECT_EQ(null_pointer.use_count(), 0);
}

TEST(SharedPointerTest, RawPointerConstructionProvidesObjectAccess) {
    SharedPointer<Tracked> pointer{new Tracked{.value = 10}};

    ASSERT_NE(pointer.get(), nullptr);
    EXPECT_TRUE(pointer);
    EXPECT_EQ(pointer.use_count(), 1);
    EXPECT_TRUE(pointer.unique());
    EXPECT_EQ((*pointer).value, 10);

    pointer->set_value(20);
    EXPECT_EQ(pointer->value, 20);
}

TEST(SharedPointerTest, MakeSharedConstructsObjectFromForwardedArguments) {
    auto pointer = Practice::Containers::make_shared<ConstructedValue>(42, "answer");

    ASSERT_TRUE(pointer);
    EXPECT_EQ(pointer.use_count(), 1);
    EXPECT_EQ(pointer->number, 42);
    EXPECT_EQ(pointer->text, "answer");
}

TEST(SharedPointerTest, MakeSharedPerfectlyForwardsMoveOnlyArguments) {
    auto argument = std::make_unique<int>(42);

    auto pointer = Practice::Containers::make_shared<MoveOnlyValue>(std::move(argument));

    EXPECT_EQ(argument, nullptr);
    ASSERT_TRUE(pointer);
    ASSERT_NE(pointer->value, nullptr);
    EXPECT_EQ(*pointer->value, 42);
}

TEST(SharedPointerTest, MakeSharedUsesNoSeparateAllocationForObject) {
    AllocationTracked::separate_object_allocations = 0;
    AllocationTracked::destructions = 0;

    {
        SharedPointer<AllocationTracked> separate{new AllocationTracked{1}};
        EXPECT_EQ(AllocationTracked::separate_object_allocations, 1);
    }

    {
        auto combined = Practice::Containers::make_shared<AllocationTracked>(2);
        EXPECT_EQ(AllocationTracked::separate_object_allocations, 1);
        EXPECT_EQ(combined->value, 2);
    }

    EXPECT_EQ(AllocationTracked::destructions, 2);
}

TEST(SharedPointerTest, MakeSharedSharesTheCombinedControlBlock) {
    auto first = Practice::Containers::make_shared<int>(42);

    SharedPointer<int> second{first};

    EXPECT_EQ(first.get(), second.get());
    EXPECT_EQ(first.use_count(), 2);
    EXPECT_EQ(second.use_count(), 2);
}

TEST(SharedPointerTest, MakeSharedReleasesAllocationWhenConstructionThrows) {
    EXPECT_THROW(
        static_cast<void>(Practice::Containers::make_shared<ThrowingValue>()),
        std::runtime_error);
}

TEST(SharedPointerTest, SharedFromThisSharesMakeSharedOwnership) {
    auto owner = Practice::Containers::make_shared<SelfShared>();
    owner->value = 42;

    auto self = owner->shared_from_this();

    EXPECT_EQ(self.get(), owner.get());
    EXPECT_EQ(self->value, 42);
    EXPECT_EQ(owner.use_count(), 2);
    EXPECT_EQ(self.use_count(), 2);
}

TEST(SharedPointerTest, SharedFromThisSharesRawPointerOwnership) {
    SharedPointer<SelfShared> owner{new SelfShared};

    auto self = owner->shared_from_this();

    EXPECT_EQ(self.get(), owner.get());
    EXPECT_EQ(owner.use_count(), 2);
    EXPECT_EQ(self.use_count(), 2);
}

TEST(SharedPointerTest, ConstSharedFromThisReturnsConstSharedPointer) {
    auto owner = Practice::Containers::make_shared<SelfShared>();
    const SelfShared& object = *owner;

    SharedPointer<const SelfShared> self = object.shared_from_this();

    EXPECT_EQ(self.get(), owner.get());
    EXPECT_EQ(owner.use_count(), 2);
}

TEST(SharedPointerTest, SharedFromThisWorksWhenOwnerUsesBaseType) {
    auto* raw_derived = new DerivedSelfShared;
    raw_derived->value = 42;
    SharedPointer<SelfSharedBase> base_owner{raw_derived};

    auto derived_owner = raw_derived->shared_from_this();

    EXPECT_EQ(derived_owner.get(), raw_derived);
    EXPECT_EQ(derived_owner->value, 42);
    EXPECT_EQ(base_owner.use_count(), 2);
    EXPECT_EQ(derived_owner.use_count(), 2);
}

TEST(SharedPointerTest, InheritedSharedFromThisUsesDerivedControlBlock) {
    auto derived_owner = Practice::Containers::make_shared<InheritedSelfSharedDerived>();
    derived_owner->value = 42;

    SharedPointer<InheritedSelfSharedBase> base_owner = derived_owner->shared_from_this();

    EXPECT_EQ(base_owner.get(), static_cast<InheritedSelfSharedBase*>(derived_owner.get()));
    EXPECT_EQ(base_owner->value, 42);
    EXPECT_EQ(derived_owner.use_count(), 2);
    EXPECT_EQ(base_owner.use_count(), 2);
}

TEST(SharedPointerTest, SharedFromThisThrowsWhenObjectHasNoOwner) {
    SelfShared object;

    EXPECT_THROW(
        static_cast<void>(object.shared_from_this()),
        std::bad_weak_ptr);
}

TEST(SharedPointerTest, CopyDoesNotInheritSharedFromThisOwnership) {
    auto owner = Practice::Containers::make_shared<SelfShared>();
    SelfShared copied = *owner;

    EXPECT_THROW(
        static_cast<void>(copied.shared_from_this()),
        std::bad_weak_ptr);
    EXPECT_EQ(owner.use_count(), 1);
}

TEST(SharedPointerTest, SharedFromThisDoesNotKeepObjectAliveByItself) {
    int destructions = 0;

    {
        auto owner = Practice::Containers::make_shared<SelfShared>();
        owner->destruction_count = &destructions;
        EXPECT_EQ(owner.use_count(), 1);
    }

    EXPECT_EQ(destructions, 1);
}

TEST(SharedPointerTest, LastOwnerDeletesObjectExactlyOnce) {
    int destructions = 0;

    {
        SharedPointer<Tracked> first{new Tracked{.destruction_count = &destructions}};
        {
            SharedPointer<Tracked> second{first};
            EXPECT_EQ(first.use_count(), 2);
            EXPECT_EQ(second.use_count(), 2);
        }

        EXPECT_EQ(first.use_count(), 1);
        EXPECT_EQ(destructions, 0);
    }

    EXPECT_EQ(destructions, 1);
}

TEST(SharedPointerTest, CopyAssignmentSharesOwnershipAndDeletesOldObject) {
    int shared_destructions = 0;
    int old_destructions = 0;
    SharedPointer<Tracked> source{
        new Tracked{.value = 42, .destruction_count = &shared_destructions}};
    SharedPointer<Tracked> destination{
        new Tracked{.value = 7, .destruction_count = &old_destructions}};

    destination = source;

    EXPECT_EQ(old_destructions, 1);
    EXPECT_EQ(source.use_count(), 2);
    EXPECT_EQ(destination.use_count(), 2);
    EXPECT_EQ(destination.get(), source.get());
    EXPECT_EQ(destination->value, 42);
}

TEST(SharedPointerTest, SelfCopyAssignmentPreservesOwnership) {
    SharedPointer<int> pointer{new int{42}};
    int* const address = pointer.get();

    pointer = pointer;

    EXPECT_EQ(pointer.get(), address);
    EXPECT_EQ(pointer.use_count(), 1);
    EXPECT_EQ(*pointer, 42);
}

TEST(SharedPointerTest, MoveConstructionTransfersOwnershipWithoutChangingCount) {
    SharedPointer<int> source{new int{42}};

    SharedPointer<int> destination{std::move(source)};

    EXPECT_FALSE(source);
    EXPECT_EQ(source.get(), nullptr);
    EXPECT_EQ(source.use_count(), 0);
    ASSERT_TRUE(destination);
    EXPECT_EQ(destination.use_count(), 1);
    EXPECT_EQ(*destination, 42);
}

TEST(SharedPointerTest, MoveAssignmentDeletesOldObjectAndTransfersOwnership) {
    int source_destructions = 0;
    int destination_destructions = 0;
    SharedPointer<Tracked> source{
        new Tracked{.value = 42, .destruction_count = &source_destructions}};
    SharedPointer<Tracked> destination{
        new Tracked{.value = 7, .destruction_count = &destination_destructions}};

    destination = std::move(source);

    EXPECT_FALSE(source);
    EXPECT_EQ(source.use_count(), 0);
    EXPECT_EQ(destination_destructions, 1);
    EXPECT_EQ(source_destructions, 0);
    ASSERT_TRUE(destination);
    EXPECT_EQ(destination.use_count(), 1);
    EXPECT_EQ(destination->value, 42);
}

TEST(SharedPointerTest, ConvertingCopySharesDerivedObjectWithBasePointer) {
    int destructions = 0;
    auto* raw_derived = new Derived{.destruction_count = &destructions};
    raw_derived->value = 99;
    SharedPointer<Derived> derived{raw_derived};

    {
        SharedPointer<Base> base{derived};

        EXPECT_EQ(derived.use_count(), 2);
        EXPECT_EQ(base.use_count(), 2);
        EXPECT_EQ(base.get(), static_cast<Base*>(derived.get()));
        EXPECT_EQ(base->value, 99);
    }

    EXPECT_EQ(destructions, 0);
    derived.reset();
    EXPECT_EQ(destructions, 1);
}

TEST(SharedPointerTest, ConvertingMoveTransfersDerivedObjectToBasePointer) {
    int destructions = 0;
    auto* raw_derived = new Derived{.destruction_count = &destructions};
    raw_derived->value = 99;
    SharedPointer<Derived> derived{raw_derived};

    SharedPointer<Base> base{std::move(derived)};

    EXPECT_FALSE(derived);
    EXPECT_EQ(derived.use_count(), 0);
    ASSERT_TRUE(base);
    EXPECT_EQ(base.use_count(), 1);
    EXPECT_EQ(base->value, 99);

    base.reset();
    EXPECT_EQ(destructions, 1);
}

TEST(SharedPointerTest, ConvertingCopyAssignmentSharesDerivedObjectWithBasePointer) {
    SharedPointer<Derived> derived{new Derived};
    derived->value = 99;
    SharedPointer<Base> base{new Base};

    base = derived;

    EXPECT_EQ(derived.use_count(), 2);
    EXPECT_EQ(base.use_count(), 2);
    EXPECT_EQ(base.get(), static_cast<Base*>(derived.get()));
    EXPECT_EQ(base->value, 99);
}

TEST(SharedPointerTest, ConvertingMoveAssignmentTransfersDerivedObjectToBasePointer) {
    SharedPointer<Derived> derived{new Derived};
    derived->value = 99;
    SharedPointer<Base> base{new Base};

    base = std::move(derived);

    EXPECT_FALSE(derived);
    EXPECT_EQ(derived.use_count(), 0);
    ASSERT_TRUE(base);
    EXPECT_EQ(base.use_count(), 1);
    EXPECT_EQ(base->value, 99);
}

TEST(SharedPointerTest, DerivedObjectIsDeletedWithoutVirtualBaseDestructor) {
    int destructions = 0;

    {
        SharedPointer<Base> base{new Derived{.destruction_count = &destructions}};
        EXPECT_EQ(base.use_count(), 1);
    }

    EXPECT_EQ(destructions, 1);
}

TEST(SharedPointerTest, ResetDeletesOldObjectAndOwnsReplacement) {
    int old_destructions = 0;
    int replacement_destructions = 0;
    SharedPointer<Tracked> pointer{
        new Tracked{.value = 1, .destruction_count = &old_destructions}};

    pointer.reset(new Tracked{.value = 2, .destruction_count = &replacement_destructions});

    EXPECT_EQ(old_destructions, 1);
    EXPECT_EQ(replacement_destructions, 0);
    ASSERT_TRUE(pointer);
    EXPECT_EQ(pointer.use_count(), 1);
    EXPECT_EQ(pointer->value, 2);

    pointer.reset();
    EXPECT_FALSE(pointer);
    EXPECT_EQ(pointer.use_count(), 0);
    EXPECT_EQ(replacement_destructions, 1);
}

TEST(SharedPointerTest, NullAssignmentReleasesOwnership) {
    int destructions = 0;
    SharedPointer<Tracked> pointer{new Tracked{.destruction_count = &destructions}};

    pointer = nullptr;

    EXPECT_FALSE(pointer);
    EXPECT_EQ(pointer.get(), nullptr);
    EXPECT_EQ(pointer.use_count(), 0);
    EXPECT_EQ(destructions, 1);
}

TEST(SharedPointerTest, SwapExchangesOwnersWithoutChangingCounts) {
    SharedPointer<int> first{new int{1}};
    SharedPointer<int> first_copy{first};
    SharedPointer<int> second{new int{2}};
    int* const first_address = first.get();
    int* const second_address = second.get();

    first.swap(second);

    EXPECT_EQ(first.get(), second_address);
    EXPECT_EQ(first.use_count(), 1);
    EXPECT_EQ(second.get(), first_address);
    EXPECT_EQ(second.use_count(), 2);
    EXPECT_EQ(first_copy.use_count(), 2);

    using std::swap;
    swap(first, second);
    EXPECT_EQ(first.get(), first_address);
    EXPECT_EQ(second.get(), second_address);
}

TEST(SharedPointerTest, EqualityComparesStoredPointers) {
    SharedPointer<int> first{new int{1}};
    SharedPointer<int> same{first};
    SharedPointer<int> different{new int{1}};
    SharedPointer<int> empty;

    EXPECT_EQ(first, same);
    EXPECT_NE(first, different);
    EXPECT_EQ(empty, nullptr);
    EXPECT_EQ(nullptr, empty);
    EXPECT_NE(first, nullptr);
    EXPECT_NE(nullptr, first);
}
} // namespace
