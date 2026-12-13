// FastCDC-style content-defined chunking (gear rolling hash). Header-only.
#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>

namespace dpa {

class FastCdc {
public:
    // min/avg/max in bytes. avg must be a power of two.
    FastCdc(size_t min_size = 2048, size_t avg_size = 8192, size_t max_size = 65536)
        : min_(min_size), max_(max_size) {
        size_t bits = 0;
        while ((size_t(1) << bits) < avg_size) ++bits;
        mask_ = (size_t(1) << bits) - 1;
        // deterministic gear table
        uint64_t x = 0x9E3779B97F4A7C15ULL;
        for (auto& g : gear_) {
            x ^= x >> 12; x ^= x << 25; x ^= x >> 27;
            g = x * 0x2545F4914F6CDD1DULL;
        }
    }

    // Split buf into chunks; returns byte offsets of chunk starts (including 0),
    // terminated by buf.size(). Produces ranges [starts[i], starts[i+1]).
    std::vector<size_t> split(const uint8_t* buf, size_t n) const {
        std::vector<size_t> starts;
        size_t pos = 0;
        starts.push_back(0);
        while (pos < n) {
            size_t len = next_cut(buf + pos, n - pos);
            pos += len;
            starts.push_back(pos);
        }
        return starts;
    }

private:
    size_t next_cut(const uint8_t* p, size_t remaining) const {
        if (remaining <= min_) return remaining;
        size_t max_len = remaining < max_ ? remaining : max_;
        uint64_t h = 0;
        size_t i = min_;
        for (; i < max_len; ++i) {
            h = (h << 1) + gear_[p[i]];
            if ((h & mask_) == 0) return i;
        }
        return max_len;
    }

    size_t min_, max_, mask_;
    uint64_t gear_[256];
};

} // namespace dpa
