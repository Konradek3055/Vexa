// A long row of numbers that many can hold without a copy: pixels of a picture, corners of a mesh. Copying a Block only counts one holder more; who changes it says so with own(),
// and gets a copy of his own when others look at it too. Reading never copies, whether the Block is const or not.
#pragma once

#include <cstddef>
#include <memory>
#include <utility>
#include <vector>

namespace vxe {

template <class T> class Block {
public:
    Block() = default;
    Block(std::vector<T> v) : p(std::make_shared<std::vector<T>>(std::move(v))) {}
    Block(std::initializer_list<T> v) : p(std::make_shared<std::vector<T>>(v)) {}
    size_t size() const { return p ? p->size() : 0; }
    bool empty() const { return !p || p->empty(); }
    const T* data() const { return p ? p->data() : nullptr; }
    const T& operator[](size_t i) const { return (*p)[i]; }
    const T* begin() const { return data(); }
    const T* end() const { return data() + size(); }
    const T& back() const { return p->back(); }
    const std::vector<T>& all() const { static const std::vector<T> none; return p ? *p : none; }
    operator const std::vector<T>&() const { return all(); }
    /** To change it. Not from several threads at once, except for places of a reference that was taken before. */
    std::vector<T>& own() {
        if (!p) p = std::make_shared<std::vector<T>>();
        else if (p.use_count() > 1) p = std::make_shared<std::vector<T>>(*p);
        return *p;
    }
    template <class... A> void assign(A&&... a) { fresh().assign(std::forward<A>(a)...); }
    void resize(size_t n) { own().resize(n); }
    void clear() { p.reset(); }
    /** Nobody else holds it. */
    bool alone() const { return !p || p.use_count() < 2; }
    bool operator==(const Block& o) const { return p == o.p || all() == o.all(); }
private:
    std::vector<T>& fresh() { if (!p || p.use_count() > 1) p = std::make_shared<std::vector<T>>(); return *p; }
    std::shared_ptr<std::vector<T>> p;
};

}  // namespace vxe
