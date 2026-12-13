// dpac - Darwinite Package Archive Codec
// Packs a package directory into a .dpm file (content-defined dedup + zstd ultra/LDM)
// and unpacks it back, byte for byte. See docs/dpa-format.md.
#include "fastcdc.hpp"
#include "sha256.hpp"

#include <zstd.h>

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>
#include <unistd.h>

namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;

static const char* kMagic = "DPA1";
static const uint16_t kVersion = 1;
static const uint16_t kFlagStored = 1; // payload is stored uncompressed

// ---------- little-endian helpers ----------
static void put_u16(Bytes& b, uint16_t v) { b.push_back(v & 0xff); b.push_back((v >> 8) & 0xff); }
static void put_u32(Bytes& b, uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back((v >> (i*8)) & 0xff); }
static void put_u64(Bytes& b, uint64_t v) { for (int i = 0; i < 8; ++i) b.push_back((v >> (i*8)) & 0xff); }

struct Reader {
    const Bytes& b; size_t p = 0; bool ok = true;
    uint8_t u8() { if (p + 1 > b.size()) { ok = false; return 0; } return b[p++]; }
    uint16_t u16() { uint16_t v = u8(); v |= uint16_t(u8()) << 8; return v; }
    uint32_t u32() { uint32_t v = 0; for (int i = 0; i < 4; ++i) v |= uint32_t(u8()) << (i*8); return v; }
    uint64_t u64() { uint64_t v = 0; for (int i = 0; i < 8; ++i) v |= uint64_t(u8()) << (i*8); return v; }
    void read(void* dst, size_t n) {
        if (p + n > b.size()) { ok = false; std::memset(dst, 0, n); return; }
        std::memcpy(dst, b.data() + p, n); p += n;
    }
};

// ---------- file io ----------
static bool read_file(const std::string& path, Bytes& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    f.seekg(0, std::ios::end);
    std::streamoff n = f.tellg();
    f.seekg(0, std::ios::beg);
    out.resize(static_cast<size_t>(n));
    if (n > 0) f.read(reinterpret_cast<char*>(out.data()), n);
    return static_cast<bool>(f) || f.eof();
}

static bool write_file(const std::string& path, const Bytes& data) {
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    return static_cast<bool>(f);
}

static std::string sh_quote(const std::string& s) {
    std::string out = "'";
    for (char c : s) { if (c == '\'') out += "'\\''"; else out += c; }
    out += "'";
    return out;
}

static bool run_capture(const std::string& cmd, Bytes& out) {
    FILE* p = popen(cmd.c_str(), "r");
    if (!p) return false;
    uint8_t buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, p)) > 0) out.insert(out.end(), buf, buf + n);
    int rc = pclose(p);
    return rc == 0;
}

// ---------- tar ----------
static bool tar_dir(const std::string& dir, Bytes& out) {
    std::string cmd = "tar --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner "
                      "--format=gnu -cf - -C " + sh_quote(dir) + " . 2>/dev/null";
    return run_capture(cmd, out);
}

static bool untar_bytes(const Bytes& tar, const std::string& dest) {
    std::error_code ec;
    fs::create_directories(dest, ec);
    char tmpl[] = "/tmp/dpacXXXXXX";
    int fd = mkstemp(tmpl);
    if (fd < 0) return false;
    close(fd);
    std::string tmp = tmpl;
    bool ok = write_file(tmp, tar);
    if (ok) {
        std::string cmd = "tar -xpf " + sh_quote(tmp) + " -C " + sh_quote(dest) + " 2>/dev/null";
        ok = std::system(cmd.c_str()) == 0;
    }
    fs::remove(tmp, ec);
    return ok;
}

// ---------- zstd ----------
static bool zstd_compress(const Bytes& src, Bytes& dst) {
    ZSTD_CCtx* c = ZSTD_createCCtx();
    if (!c) return false;
    ZSTD_CCtx_setParameter(c, ZSTD_c_compressionLevel, 22);
    ZSTD_CCtx_setParameter(c, ZSTD_c_windowLog, 27);
    ZSTD_CCtx_setParameter(c, ZSTD_c_enableLongDistanceMatching, 1);
    ZSTD_CCtx_setParameter(c, ZSTD_c_contentSizeFlag, 1);
    ZSTD_CCtx_setParameter(c, ZSTD_c_checksumFlag, 1);
    size_t bound = ZSTD_compressBound(src.size());
    dst.resize(bound);
    size_t r = ZSTD_compress2(c, dst.data(), bound, src.data(), src.size());
    ZSTD_freeCCtx(c);
    if (ZSTD_isError(r)) return false;
    dst.resize(r);
    return true;
}

static bool zstd_decompress(const uint8_t* src, size_t src_n, Bytes& dst, size_t raw_size) {
    dst.resize(raw_size);
    size_t r = ZSTD_decompress(dst.data(), raw_size, src, src_n);
    if (ZSTD_isError(r) || r != raw_size) return false;
    return true;
}

// ---------- format ----------
struct Archive {
    uint16_t flags = 0;
    uint64_t original_size = 0;
    std::vector<uint32_t> logical;        // blob_id per logical chunk, in order
    struct Unique { uint32_t raw_size; std::array<uint8_t,16> hash; };
    std::vector<Unique> unique;
    Bytes payload;                        // compressed or stored unique-blob stream
    uint64_t payload_raw_size = 0;
};

static bool pack(const std::string& dir, const std::string& out_path) {
    Bytes tar;
    if (!tar_dir(dir, tar)) { std::cerr << "dpac: could not tar " << dir << "\n"; return false; }

    dpa::FastCdc cdc; // default 2K/8K/64K
    std::vector<size_t> cuts = cdc.split(tar.data(), tar.size());

    Archive a;
    a.flags = 0;
    a.original_size = tar.size();

    // unique blob stream + dedup map keyed by 16-byte hash
    Bytes unique_stream;
    std::unordered_map<std::string, uint32_t> seen;
    std::map<std::pair<uint32_t,std::string>, uint32_t> guard;

    for (size_t i = 0; i + 1 < cuts.size(); ++i) {
        size_t off = cuts[i], len = cuts[i+1] - cuts[i];
        auto h = dpa::Sha256::hash(tar.data() + off, len);
        std::array<uint8_t,16> h16{};
        std::memcpy(h16.data(), h.data(), 16);
        std::string key(reinterpret_cast<const char*>(h16.data()), 16);
        auto it = seen.find(key);
        if (it != seen.end()) {
            a.logical.push_back(it->second);
            continue;
        }
        uint32_t id = static_cast<uint32_t>(a.unique.size());
        seen.emplace(key, id);
        Archive::Unique u{};
        u.raw_size = static_cast<uint32_t>(len);
        u.hash = h16;
        a.unique.push_back(u);
        unique_stream.insert(unique_stream.end(), tar.begin() + off, tar.begin() + off + len);
        a.logical.push_back(id);
    }

    a.payload_raw_size = unique_stream.size();
    Bytes comp;
    if (zstd_compress(unique_stream, comp) && comp.size() < unique_stream.size()) {
        a.payload = std::move(comp);
    } else {
        a.flags |= kFlagStored;
        a.payload = std::move(unique_stream);
    }

    // serialize
    Bytes out;
    out.insert(out.end(), kMagic, kMagic + 4);
    put_u16(out, kVersion);
    put_u16(out, a.flags);
    put_u64(out, static_cast<uint64_t>(a.logical.size()));
    put_u64(out, static_cast<uint64_t>(a.unique.size()));
    put_u64(out, a.original_size);
    put_u64(out, a.payload_raw_size);
    put_u64(out, static_cast<uint64_t>(a.payload.size()));
    for (uint32_t id : a.logical) put_u32(out, id);
    for (const auto& u : a.unique) { put_u32(out, u.raw_size); out.insert(out.end(), u.hash.begin(), u.hash.end()); }
    out.insert(out.end(), a.payload.begin(), a.payload.end());

    if (!write_file(out_path, out)) { std::cerr << "dpac: could not write " << out_path << "\n"; return false; }

    double ratio = out.size() ? double(a.original_size) / double(out.size()) : 0;
    std::cerr << "packed " << dir << " -> " << out_path
              << "  (" << a.original_size << " -> " << out.size() << " bytes, "
              << ratio << "x, " << a.logical.size() << " chunks, "
              << a.unique.size() << " unique)\n";
    return true;
}

static bool parse_archive(const Bytes& in, Archive& a) {
    Reader r{in};
    char magic[4];
    r.read(magic, 4);
    if (std::memcmp(magic, kMagic, 4) != 0) { std::cerr << "dpac: bad magic\n"; return false; }
    uint16_t ver = r.u16();
    if (ver != kVersion) { std::cerr << "dpac: unsupported version " << ver << "\n"; return false; }
    a.flags = r.u16();
    uint64_t chunk_count = r.u64();
    uint64_t unique_count = r.u64();
    a.original_size = r.u64();
    a.payload_raw_size = r.u64();
    uint64_t payload_size = r.u64();
    if (!r.ok) { std::cerr << "dpac: truncated header\n"; return false; }
    if (chunk_count > (1ull << 32) || unique_count > (1ull << 32)) { std::cerr << "dpac: absurd counts\n"; return false; }

    a.logical.resize(chunk_count);
    for (auto& id : a.logical) id = r.u32();
    a.unique.resize(unique_count);
    for (auto& u : a.unique) { u.raw_size = r.u32(); r.read(u.hash.data(), 16); }
    if (!r.ok) { std::cerr << "dpac: truncated tables\n"; return false; }
    if (r.p + payload_size != in.size()) { std::cerr << "dpac: payload size mismatch\n"; return false; }
    a.payload.assign(in.begin() + r.p, in.end());
    return true;
}

static bool reconstruct(const Archive& a, Bytes& tar) {
    Bytes raw;
    if (a.flags & kFlagStored) {
        raw = a.payload;
    } else {
        if (!zstd_decompress(a.payload.data(), a.payload.size(), raw, a.payload_raw_size)) {
            std::cerr << "dpac: decompression failed\n"; return false;
        }
    }
    if (raw.size() != a.payload_raw_size) { std::cerr << "dpac: raw size mismatch\n"; return false; }

    std::vector<uint64_t> offsets(a.unique.size() + 1, 0);
    for (size_t i = 0; i < a.unique.size(); ++i) offsets[i+1] = offsets[i] + a.unique[i].raw_size;

    tar.clear();
    tar.reserve(a.original_size);
    for (uint32_t id : a.logical) {
        if (id >= a.unique.size()) { std::cerr << "dpac: bad blob id\n"; return false; }
        const auto& u = a.unique[id];
        tar.insert(tar.end(), raw.begin() + offsets[id], raw.begin() + offsets[id] + u.raw_size);
    }
    if (tar.size() != a.original_size) { std::cerr << "dpac: reconstructed size mismatch\n"; return false; }
    return true;
}

static bool unpack(const std::string& in_path, const std::string& dest) {
    Bytes in;
    if (!read_file(in_path, in)) { std::cerr << "dpac: could not read " << in_path << "\n"; return false; }
    Archive a;
    if (!parse_archive(in, a)) return false;
    Bytes tar;
    if (!reconstruct(a, tar)) return false;
    if (!untar_bytes(tar, dest)) { std::cerr << "dpac: untar failed\n"; return false; }
    std::cerr << "unpacked " << in_path << " -> " << dest << "\n";
    return true;
}

static bool info(const std::string& in_path) {
    Bytes in;
    if (!read_file(in_path, in)) { std::cerr << "dpac: could not read " << in_path << "\n"; return false; }
    Archive a;
    if (!parse_archive(in, a)) return false;
    uint64_t unique_raw = 0;
    for (auto& u : a.unique) unique_raw += u.raw_size;
    double cr = a.payload_raw_size ? double(a.payload_raw_size) / double(a.payload.size()) : 0;
    double dedup = unique_raw ? double(a.payload_raw_size) / double(unique_raw) : 0;
    std::cout << "file:            " << in_path << "\n"
              << "original_size:   " << a.original_size << "\n"
              << "stored_size:     " << in.size() << "\n"
              << "chunks:          " << a.logical.size() << "\n"
              << "unique_chunks:   " << a.unique.size() << "\n"
              << "payload_raw:     " << a.payload_raw_size << "\n"
              << "payload_cmp:     " << a.payload.size() << "\n"
              << "codec:           " << ((a.flags & kFlagStored) ? "stored" : "zstd-22-ldm27") << "\n";
    if (a.original_size) std::cout << "total_ratio:     " << double(a.original_size) / double(in.size()) << "x\n";
    if (cr) std::cout << "zstd_ratio:      " << cr << "x\n";
    if (dedup) std::cout << "dedup_ratio:     " << dedup << "x\n";
    return true;
}

static bool verify(const std::string& in_path) {
    Bytes in;
    if (!read_file(in_path, in)) return false;
    Archive a;
    if (!parse_archive(in, a)) return false;
    // independent hash check on decompressed blob stream
    Bytes raw;
    if (a.flags & kFlagStored) raw = a.payload;
    else if (!zstd_decompress(a.payload.data(), a.payload.size(), raw, a.payload_raw_size)) {
        std::cerr << "dpac: decompression failed\n"; return false;
    }
    uint64_t off = 0;
    for (size_t i = 0; i < a.unique.size(); ++i) {
        const auto& u = a.unique[i];
        if (off + u.raw_size > raw.size()) { std::cerr << "dpac: blob out of range\n"; return false; }
        auto h = dpa::Sha256::hash(raw.data() + off, u.raw_size);
        if (std::memcmp(h.data(), u.hash.data(), 16) != 0) {
            std::cerr << "dpac: hash mismatch on blob " << i << "\n"; return false;
        }
        off += u.raw_size;
    }
    if (off != raw.size()) { std::cerr << "dpac: trailing payload\n"; return false; }
    Bytes tar;
    if (!reconstruct(a, tar)) return false;
    std::cout << "OK " << in_path << " (" << a.original_size << " bytes, "
              << a.logical.size() << " chunks, " << a.unique.size() << " unique)\n";
    return true;
}

static int usage() {
    std::cerr <<
        "dpac - Darwinite Package Archive Codec (.dpm)\n"
        "usage:\n"
        "  dpac pack   <dir>     <out.dpm>\n"
        "  dpac unpack <in.dpm>  <dir>\n"
        "  dpac info   <in.dpm>\n"
        "  dpac verify <in.dpm>\n";
    return 2;
}

int main(int argc, char** argv) {
    if (argc < 3) return usage();
    std::string cmd = argv[1];
    if (cmd == "pack" && argc == 4) return pack(argv[2], argv[3]) ? 0 : 1;
    if (cmd == "unpack" && argc == 4) return unpack(argv[2], argv[3]) ? 0 : 1;
    if (cmd == "info" && argc == 3) return info(argv[2]) ? 0 : 1;
    if (cmd == "verify" && argc == 3) return verify(argv[2]) ? 0 : 1;
    return usage();
}
