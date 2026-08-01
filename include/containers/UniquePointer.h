#include <memory>
#include <type_traits>
#include <vector>

auto x = std::vector<int>();
auto y = std::unique_ptr<int>();

template <typename ValueT>
struct DefaultDelete {
    constexpr DefaultDelete() noexcept = default;

    void operator()(ValueT* ptr) {
        static_assert(not std::is_void_v<ValueT>, "can't delete incomplete type");
        static_assert(sizeof(ValueT) > 0, "can't delete incomplete type");
        delete ptr;
    }
};

template <typename ElemT, typename DeleteT = DefaultDelete<ElemT>>
class UniquePointer {
public:
    using pointer = ElemT*;
    using element_type = ElemT;
    using deleter_type = DeleteT;

    constexpr UniquePointer() noexcept : ptr_(), deleter_() {}

    constexpr UniquePointer(nullptr_t) noexcept : ptr_(), deleter_() {}

    explicit UniquePointer(pointer ptr) : ptr_(ptr), deleter_() {}

    UniquePointer(pointer ptr, const deleter_type& d) : ptr_(ptr), deleter_(d) {}

    UniquePointer(pointer ptr, deleter_type&& d) : ptr_(ptr), deleter_(std::move(d)) {}

private:
    [[no_unique_address]] element_type ptr_;
    [[no_unique_address]] deleter_type deleter_;
};
