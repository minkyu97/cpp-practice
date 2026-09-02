#include <gtest/gtest.h>

#include <type_traits>
#include <utility>
#include <vector>

#include <idioms/type_erasure/Shape.h>

using Practice::Idioms::TypeErasure::Shape;

namespace {

struct CircleSpy {
    int* calls;

    void draw() const {
        ++*calls;
    }
};

struct SquareSpy {
    int* calls;

    void draw() const {
        ++*calls;
    }
};

static_assert(std::is_move_constructible_v<Shape>);
static_assert(std::is_move_assignable_v<Shape>);
static_assert(std::is_copy_constructible_v<Shape>);
static_assert(std::is_copy_assignable_v<Shape>);

TEST(ShapeTest, DrawDelegatesToStoredObject) {
    int calls = 0;
    const Shape shape{CircleSpy{&calls}};

    shape.draw();

    EXPECT_EQ(calls, 1);
}

TEST(ShapeTest, StoresUnrelatedConcreteTypesUniformly) {
    int circle_calls = 0;
    int square_calls = 0;

    std::vector<Shape> shapes;
    shapes.emplace_back(CircleSpy{&circle_calls});
    shapes.emplace_back(SquareSpy{&square_calls});

    for (const Shape& shape : shapes) {
        shape.draw();
    }

    EXPECT_EQ(circle_calls, 1);
    EXPECT_EQ(square_calls, 1);
}

TEST(ShapeTest, MoveTransfersErasedObject) {
    int calls = 0;
    Shape source{CircleSpy{&calls}};

    Shape destination{std::move(source)};
    destination.draw();

    EXPECT_EQ(calls, 1);
}

} // namespace
