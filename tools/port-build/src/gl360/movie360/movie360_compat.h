#pragma once
/* C++03 compat shim for port/media on VS2010 XDK. */
#include <stddef.h>
#include <stdint.h>
#include <vector>

#if defined(_MSC_VER) && (_MSC_VER < 1700)
#define M360_NO_CPP11
#endif

#ifdef M360_NO_CPP11
#define constexpr const
#define nullptr NULL
#define noexcept
#endif

namespace m360 {

template<typename T>
class optional {
    bool has_;
    T val_;
public:
    optional(): has_(false), val_() {}
    optional(const T& v): has_(true), val_(v) {}
    bool has_value() const { return has_; }
    explicit operator bool() const { return has_; }
    T& value() { return val_; }
    const T& value() const { return val_; }
    T& operator*() { return val_; }
    const T& operator*() const { return val_; }
    T* operator->() { return &val_; }
    const T* operator->() const { return &val_; }
    void reset() { has_ = false; val_ = T(); }
};

template<typename T>
class span {
    const T* data_;
    size_t size_;
public:
    span(): data_(NULL), size_(0) {}
    span(const T* d, size_t s): data_(d), size_(s) {}
    span(const std::vector<T>& v): data_(v.empty()?NULL:&v[0]), size_(v.size()) {}
    const T* data() const { return data_; }
    size_t size() const { return size_; }
    bool empty() const { return size_ == 0; }
    const T& operator[](size_t i) const { return data_[i]; }
};

} // namespace m360
