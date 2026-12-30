// A long row of numbers that many can hold without a copy: pixels of a picture, corners of a mesh. Copying a Block only counts one holder more; who changes it says so with own(),
// and gets a copy of his own when others look at it too. Reading never copies, whether the Block is const or not.
#pragma once

#include <algorithm>
#include <cstddef>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>

namespace vxe {

/** What lies in a file and is only looked at: the system may take its room in the memory back whenever it needs it, and reads it again. */
struct FarBytes { const void* at = nullptr; size_t size = 0; std::shared_ptr<void> file; };

template <class T> class Block {
    struct Body { std::vector<T> v; FarBytes far; std::once_flag near; };
public:
    Block() = default;
    Block(std::vector<T> v) : p(std::make_shared<Body>()) { p->v = std::move(v); }
    Block(std::initializer_list<T> v) : p(std::make_shared<Body>()) { p->v = v; }
    /** Shows what lies in a file. Changing it makes a copy in the memory. */
    explicit Block(FarBytes far) : p(std::make_shared<Body>()) { p->far = std::move(far); }
    size_t size() const { return !p ? 0 : p->far.at ? p->far.size / sizeof(T) : p->v.size(); }
    bool empty() const { return !size(); }
    const T* data() const { return !p ? nullptr : p->far.at ? (const T*)p->far.at : p->v.data(); }
    const T& operator[](size_t i) const { return data()[i]; }
    const T* begin() const { return data(); }
    const T* end() const { return data() + size(); }
    const T& back() const { return data()[size() - 1]; }
    /** As a vector. Of something in a file this makes a copy that stays: begin() and end() do without. */
    const std::vector<T>& all() const {
        static const std::vector<T> none;
        if (!p) return none;
        if (p->far.at) std::call_once(p->near, [&] { p->v.assign(begin(), end()); });
        return p->v;
    }
    operator const std::vector<T>&() const { return all(); }
    /** To change it. Not from several threads at once, except for places of a reference that was taken before. */
    std::vector<T>& own() {
        if (!p) p = std::make_shared<Body>();
        else if (p.use_count() > 1 || p->far.at) { auto n = std::make_shared<Body>(); n->v.assign(begin(), end()); p = std::move(n); }
        return p->v;
    }
    template <class... A> void assign(A&&... a) { fresh().assign(std::forward<A>(a)...); }
    void resize(size_t n) { own().resize(n); }
    void clear() { p.reset(); }
    /** Nobody else holds it. */
    bool alone() const { return !p || p.use_count() < 2; }
    /** How much of the memory is its own. */
    size_t near() const { return p ? p->v.size() * sizeof(T) : 0; }
    bool operator==(const Block& o) const { return p == o.p || (size() == o.size() && std::equal(begin(), end(), o.begin())); }
private:
    std::vector<T>& fresh() { if (!p || p.use_count() > 1 || p->far.at) p = std::make_shared<Body>(); return p->v; }
    std::shared_ptr<Body> p;
};

}  // namespace vxe
