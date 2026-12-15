#include <stddef.h>
#include "../mapper_library.h"
#include <android/hardware/graphics/mapper/IMapper.h>
#include <cassert>
#include <cerrno>
#include <cstring>
#include <dlfcn.h>

static AIMapper mapper = {};
static AIMapper_Error loadError = AIMAPPER_ERROR_NONE;
static bool declared = false, hasSymbol = true;
static int closes;
static int token;

extern "C" void *AServiceManager_openDeclaredPassthroughHal(const char *type,
                                                            const char *suffix, int flags) {
    assert(!strcmp(type, "mapper") && !strcmp(suffix, "minigbm"));
    assert(flags == (RTLD_NOW | RTLD_LOCAL));
    return declared ? &token : nullptr;
}

static AIMapper_Error load(AIMapper **result) {
    *result = &mapper;
    return loadError;
}

extern "C" void *__real_dlsym(void *, const char *);
extern "C" int __real_dlclose(void *);
extern "C" void *__wrap_dlsym(void *library, const char *name) {
    if (library != &token)
        return __real_dlsym(library, name);
    assert(library == &token && !strcmp(name, "AIMapper_loadIMapper"));
    return hasSymbol ? reinterpret_cast<void *>(&load) : nullptr;
}

extern "C" int __wrap_dlclose(void *library) {
    if (library != &token)
        return __real_dlclose(library);
    ++closes;
    return 0;
}

int main() {
    {
        ps4::MapperLibrary library;
        assert(library.load(nullptr) == -EINVAL);
        assert(library.load("minigbm") == -ENOENT);
        declared = true;
        hasSymbol = false;
        assert(library.load("minigbm") == -EIO && closes == 1);
        hasSymbol = true;
        loadError = AIMAPPER_ERROR_NO_RESOURCES;
        assert(library.load("minigbm") == -EIO && closes == 2);
        loadError = AIMAPPER_ERROR_NONE;
        assert(library.load("minigbm") == -EOPNOTSUPP && closes == 3);
        mapper.version = AIMAPPER_VERSION_5;
        assert(!library.load("minigbm") && library.get() == &mapper);
        assert(library.load("minigbm") == -EBUSY && closes == 3);
    }
    assert(closes == 4);
}
