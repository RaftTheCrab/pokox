#pragma once
// Minimal <atlbase.h> stand-in for MSVC Build Tools installed without the ATL
// component. DiligentCore's DXC shader compiler only needs CComPtr<T>; this
// header supplies that subset (com reference counting over IUnknown).
#include <cstddef>
#include <unknwn.h>

template <class T>
class CComPtr {
 public:
  using element_type = T;

  T* p = nullptr;

  CComPtr() noexcept = default;
  CComPtr(std::nullptr_t) noexcept {}
  CComPtr(T* other) noexcept : p(other) {
    if (p != nullptr) p->AddRef();
  }
  CComPtr(const CComPtr& other) noexcept : p(other.p) {
    if (p != nullptr) p->AddRef();
  }
  CComPtr(CComPtr&& other) noexcept : p(other.p) { other.p = nullptr; }
  ~CComPtr() { Reset(); }

  CComPtr& operator=(std::nullptr_t) noexcept {
    Reset();
    return *this;
  }
  CComPtr& operator=(T* other) noexcept {
    if (other != p) {
      if (other != nullptr) other->AddRef();
      Reset();
      p = other;
    }
    return *this;
  }
  CComPtr& operator=(const CComPtr& other) noexcept { return *this = other.p; }
  CComPtr& operator=(CComPtr&& other) noexcept {
    if (this != &other) {
      Reset();
      p = other.p;
      other.p = nullptr;
    }
    return *this;
  }

  T** operator&() noexcept { return &p; }
  operator T*() const noexcept { return p; }
  T* operator->() const noexcept { return p; }
  T& operator*() const noexcept { return *p; }
  explicit operator bool() const noexcept { return p != nullptr; }

  void Attach(T* other) noexcept {
    Reset();
    p = other;
  }
  T* Detach() noexcept {
    T* detached = p;
    p = nullptr;
    return detached;
  }
  void Release() noexcept { Reset(); }
  void Reset() noexcept {
    T* released = p;
    p = nullptr;
    if (released != nullptr) released->Release();
  }
  T* get() const noexcept { return p; }
  T** GetAddressOf() noexcept { return &p; }
  T* const* GetAddressOf() const noexcept { return &p; }
};
