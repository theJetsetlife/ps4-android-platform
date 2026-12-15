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
    // Discover the default allocator without blocking the display thread.
    int loadDeclaredAllocator();
    const AIMapper *get() const { return mapper_; }

private:
    void *library_ = nullptr;
    AIMapper *mapper_ = nullptr;
};

}
