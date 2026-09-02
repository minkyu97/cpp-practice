#pragma once

#include <memory>
#include <utility>

namespace Practice::Idioms::TypeErasure {
class Shape {
private:
    struct Concept {
        virtual ~Concept() = default;
        virtual void draw() const = 0;
        virtual std::unique_ptr<Concept> clone() const = 0;
    };

    template <typename T>
    struct Model : Concept {
        T object;
        Model(T obj): object(std::move(obj)) {}

        void draw() const override {
            object.draw();
        }

        std::unique_ptr<Concept> clone() const override {
            return std::make_unique<Model<T>>(object);
        }
    };

    std::unique_ptr<Concept> ptr;

public:
    template <typename T>
    Shape(T obj): ptr(std::make_unique<Model<T>>(std::move(obj))) {}

    Shape(const Shape& other) : ptr(other.ptr ? other.ptr->clone() : nullptr) {}
    Shape& operator=(const Shape& other) {
        ptr = other.ptr ? other.ptr->clone() : nullptr;
        return *this;
    }

    Shape(Shape&&) noexcept = default;
    Shape& operator=(Shape&&) noexcept = default;

    void draw() const {
        ptr->draw();
    }
};
} // namespace Practice::Idioms::TypeErasure