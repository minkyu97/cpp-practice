#include <gtest/gtest.h>

#include <concepts>
#include <memory>
#include <utility>

#include <idioms/CRTP/CRTPBase.h>

using Practice::Idioms::CRTP::CRTPBase;

namespace {

template <typename Derived>
class CounterInterface : public CRTPBase<Derived> {
public:
    void increment() {
        this->self().incrementImpl();
    }

    int value() const {
        return this->self().valueImpl();
    }
};

class Counter final : public CounterInterface<Counter> {
private:
    void incrementImpl() {
        ++value_;
    }

    int valueImpl() const {
        return value_;
    }

    int value_ = 0;

    friend class CounterInterface<Counter>;
};

static_assert(std::same_as<decltype(std::declval<Counter&>().self()), Counter&>);
static_assert(std::same_as<decltype(std::declval<const Counter&>().self()), const Counter&>);

TEST(CRTPTest, NonConstSelfReturnsReferenceToDerivedObject) {
    Counter counter;

    Counter& derived = counter.self();

    EXPECT_EQ(std::addressof(derived), std::addressof(counter));
}

TEST(CRTPTest, ConstSelfReturnsConstReferenceToDerivedObject) {
    const Counter counter;

    const Counter& derived = counter.self();

    EXPECT_EQ(std::addressof(derived), std::addressof(counter));
}

TEST(CRTPTest, BaseInterfaceStaticallyDispatchesToDerivedImplementation) {
    Counter counter;

    counter.increment();
    counter.increment();

    const Counter& read_only_counter = counter;
    EXPECT_EQ(read_only_counter.value(), 2);
}

} // namespace
