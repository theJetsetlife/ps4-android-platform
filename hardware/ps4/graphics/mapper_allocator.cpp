#include "mapper_library.h"
#include <aidl/android/hardware/graphics/allocator/IAllocator.h>
#include <android/binder_manager.h>
#include <cerrno>
#include <string>

namespace ps4 {

int MapperLibrary::loadDeclaredAllocator() {
    using aidl::android::hardware::graphics::allocator::IAllocator;
    if (library_)
        return -EBUSY;
    const std::string instance = std::string(IAllocator::descriptor) + "/default";
    if (!AServiceManager_isDeclared(instance.c_str()))
        return -ENOENT;
    // The instance is declared, so init will register it. Wait for it like
    // Gralloc5's waitForAllocator(): at boot the composer client can be
    // created before the allocator calls addService.
    ndk::SpAIBinder binder(AServiceManager_waitForService(instance.c_str()));
    if (!binder.get())
        return -EAGAIN;
    auto allocator = IAllocator::fromBinder(binder);
    if (!allocator)
        return -EPROTO;
    std::string suffix;
    if (!allocator->getIMapperLibrarySuffix(&suffix).isOk())
        return -EIO;
    if (suffix.empty() || suffix.find('\0') != std::string::npos)
        return -EPROTO;
    return load(suffix.c_str());
}

}
