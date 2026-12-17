#pragma once

struct AIMapper;

namespace ps4 {

// Keep the library alive until every imported buffer has been freed.
class MapperLibrary {
public:
    MapperLibrary() = default;
    ~MapperLibrary();
    MapperLibrary(const MapperLibrary &) = delete;
    MapperLibrary &operator=(const MapperLibrary &) = delete;

    // Use the suffix returned by the graphics allocator.
    int load(const char *suffix);
    // Load the mapper named by the declared default allocator. Blocks until
    // that allocator registers, so call it from a Binder thread or startup,
    // never from the display thread. Returns -ENOENT when none is declared.
    int loadDeclaredAllocator();
    const AIMapper *get() const { return mapper_; }

private:
    void *library_ = nullptr;
    AIMapper *mapper_ = nullptr;
};

}
