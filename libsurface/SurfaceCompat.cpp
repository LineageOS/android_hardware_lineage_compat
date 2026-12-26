#include <gui/Surface.h>

#include <new>
#include <optional>

extern "C" __attribute__((visibility("default")))
void surface_ctor_legacy_abi(
        android::Surface* self,
        const android::sp<android::IGraphicBufferProducer>& bufferProducer,
        bool controlledByApp,
        const android::sp<android::IBinder>& surfaceControlHandle)
        __asm__("_ZN7android7SurfaceC1ERKNS_2spINS_22IGraphicBufferProducerEEEbRKNS1_INS_7IBinderEEE");

extern "C" __attribute__((visibility("default")))
void surface_ctor_legacy_abi(
        android::Surface* self,
        const android::sp<android::IGraphicBufferProducer>& bufferProducer,
        bool controlledByApp,
        const android::sp<android::IBinder>& surfaceControlHandle) {
    ::new (static_cast<void*>(self)) android::Surface(
            bufferProducer,
            controlledByApp,
            surfaceControlHandle,
            std::nullopt);
}
