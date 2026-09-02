namespace Practice::Idioms::CRTP {
template <typename Derived>
class CRTPBase {
public:
    Derived& self() {
        return *static_cast<Derived*>(this);
    }

    const Derived& self() const {
        return *static_cast<const Derived*>(this);
    }
};
}
