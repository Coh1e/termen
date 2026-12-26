#pragma once
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

namespace termole {
/* The writer owns the grid, while paint snapshots can retire on another
   thread. Charge the allocation once, until the final reader releases it. */
struct SixelTile {
    using Budget=std::atomic<size_t>;
    std::shared_ptr<Budget> bytes;
    unsigned width,height;
    std::vector<uint32_t> pixels;
    SixelTile(std::shared_ptr<Budget> counter,unsigned w,unsigned h)
        : bytes(counter),width(w),height(h),pixels(size_t(w)*h) {
        bytes->fetch_add(cost(w,h),std::memory_order_relaxed);
    }
    SixelTile(const SixelTile&)=delete;
    ~SixelTile() { bytes->fetch_sub(cost(width,height),std::memory_order_relaxed); }
    static size_t cost(unsigned w,unsigned h) {
        return sizeof(SixelTile)+32+size_t(w)*h*sizeof(uint32_t);
    }
};
}
