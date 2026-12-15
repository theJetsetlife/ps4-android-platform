#include "mapper_library.h"
#include <android/binder_manager.h>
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

}
