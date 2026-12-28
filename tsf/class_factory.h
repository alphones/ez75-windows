#ifndef EZTSF_CLASS_FACTORY_H
#define EZTSF_CLASS_FACTORY_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <unknwn.h>

#include <atomic>

namespace ez75::tsf {

class EzClassFactory final : public IClassFactory {
public:
    EzClassFactory();
    ~EzClassFactory();

    EzClassFactory(const EzClassFactory &) = delete;
    EzClassFactory &operator=(const EzClassFactory &) = delete;

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void **ppvObj) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;

    // IClassFactory
    STDMETHODIMP CreateInstance(IUnknown *pUnkOuter, REFIID riid,
                                void **ppvObj) override;
    STDMETHODIMP LockServer(BOOL fLock) override;

private:
    std::atomic<LONG> refCount_{1};
};

} // namespace ez75::tsf

#endif
