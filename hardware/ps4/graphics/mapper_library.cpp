#include "mapper_library.h"
#include <android/binder_manager.h>
#include <aidl/android/hardware/graphics/allocator/IAllocator.h>
#include <android/hardware/graphics/mapper/IMapper.h>
#include <cerrno>
#include <dlfcn.h>

namespace ps4 {

MapperLibrary::~MapperLibrary() {
    if (library_)
        dlclose(library_);
}

int MapperLibrary::load(const char *suffix) {
    if (!suffix || !*suffix)
        return -EINVAL;
    if (library_)
        return -EBUSY;
    void *library = AServiceManager_openDeclaredPassthroughHal("mapper", suffix,
                                                              RTLD_NOW | RTLD_LOCAL);
    if (!library)
        return -ENOENT;

    auto loadMapper = reinterpret_cast<decltype(&AIMapper_loadIMapper)>(
            dlsym(library, "AIMapper_loadIMapper"));
    AIMapper *mapper = nullptr;
    if (!loadMapper || loadMapper(&mapper) != AIMAPPER_ERROR_NONE || !mapper) {
        dlclose(library);
        return -EIO;
    }
    if (mapper->version < AIMAPPER_VERSION_5) {
        dlclose(library);
        return -EOPNOTSUPP;
    }
    library_ = library;
    mapper_ = mapper;
    return 0;
}

int MapperLibrary::loadDeclaredAllocator() {
    using aidl::android::hardware::graphics::allocator::IAllocator;
    if (library_)
        return -EBUSY;
    const std::string instance = std::string(IAllocator::descriptor) + "/default";
    if (!AServiceManager_isDeclared(instance.c_str()))
        return -ENOENT;
    ndk::SpAIBinder binder(AServiceManager_checkService(instance.c_str()));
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
