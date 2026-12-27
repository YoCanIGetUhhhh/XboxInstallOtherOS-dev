/* The little that the shader converter needs of ATL */
#pragma once
template<class T> class CComPtr {
public:
    T *p = nullptr;
    CComPtr() {}
    CComPtr(T *q) : p(q) { if (p) p->AddRef(); }
    CComPtr(const CComPtr &o) : p(o.p) { if (p) p->AddRef(); }
    ~CComPtr() { if (p) p->Release(); }
    T *operator=(T *q) { if (q) q->AddRef(); T *o = p; p = q; if (o) o->Release(); return p; }
    T *operator=(const CComPtr &o) { return *this = o.p; }
    operator T *() const { return p; }
    T &operator*() const { return *p; }
    T **operator&() { return &p; }
    T *operator->() const { return p; }
    bool operator!() const { return !p; }
    void Release() { T *o = p; p = nullptr; if (o) o->Release(); }
    void Attach(T *q) { if (p) p->Release(); p = q; }
    T *Detach() { T *o = p; p = nullptr; return o; }
};
