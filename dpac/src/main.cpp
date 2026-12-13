


#include "fastcdc.hpp"
#include "sha256.hpp"

#include <zstd.h>

#include <array>
#include <algorithm>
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
static const uint16_t kFlagStored = 1; 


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

static void put_octal(char* f, size_t width, uint64_t v) {
    std::memset(f, '0', width - 1);
    f[width - 1] = '\0';
    size_t i = width - 1;
    while (v && i > 0) { f[--i] = char('0' + (v & 7)); v >>= 3; }
}

static void put_chksum(char* f, uint64_t v) {
    std::memset(f, '0', 6);
    f[6] = '\0';
    f[7] = ' ';
    size_t i = 6;
    while (v && i > 0) { f[--i] = char('0' + (v & 7)); v >>= 3; }
}

static bool get_octal(const char* f, size_t n, uint64_t& v) {
    v = 0;
    size_t i = 0;
    while (i < n && (f[i] == ' ' || f[i] == '\0')) ++i;
    for (; i < n && f[i] >= '0' && f[i] <= '7'; ++i) v = v * 8 + uint64_t(f[i] - '0');
    return true;
}

static bool split_ustar_name(const std::string& name, std::string& prefix, std::string& base) {
    if (name.size() <= 100) { prefix.clear(); base = name; return true; }
    std::string best_prefix, best_base;
    for (size_t i = 0; i < name.size(); ++i) {
        if (name[i] != '/') continue;
        size_t plen = i;
        size_t blen = name.size() - i - 1;
        if (plen <= 155 && blen <= 100 && blen > 0) {
            best_prefix = name.substr(0, plen);
            best_base = name.substr(i + 1);
        }
    }
    if (best_base.empty()) return false;
    prefix = best_prefix;
    base = best_base;
    return true;
}

static void append_data(Bytes& out, const uint8_t* p, size_t n) {
    if (n) out.insert(out.end(), p, p + n);
    size_t pad = (512 - (n % 512)) % 512;
    out.insert(out.end(), pad, 0);
}

static void write_header_fixed(Bytes& out, const std::string& base, const std::string& prefix,
                               char type, uint64_t size, uint64_t mode, const std::string& link) {
    char h[512];
    std::memset(h, 0, sizeof h);
    std::memcpy(h, base.data(), std::min<size_t>(base.size(), 100));
    put_octal(h + 100, 8, mode & 07777);
    put_octal(h + 108, 8, 0);
    put_octal(h + 116, 8, 0);
    put_octal(h + 124, 12, size);
    put_octal(h + 136, 12, 0);
    std::memset(h + 148, ' ', 8);
    h[156] = type;
    std::memcpy(h + 157, link.data(), std::min<size_t>(link.size(), 100));
    std::memcpy(h + 257, "ustar", 5);
    h[262] = '\0';
    h[263] = '0';
    h[264] = '0';
    if (!prefix.empty()) std::memcpy(h + 345, prefix.data(), std::min<size_t>(prefix.size(), 155));
    unsigned sum = 0;
    for (int i = 0; i < 512; ++i) sum += static_cast<unsigned char>(h[i]);
    put_chksum(h + 148, sum);
    out.insert(out.end(), h, h + 512);
}

static void write_longname(Bytes& out, const std::string& name) {
    std::string data = name;
    data.push_back('\0');
    write_header_fixed(out, "././@LongLink", "", 'L', data.size(), 0644, "");
    append_data(out, reinterpret_cast<const uint8_t*>(data.data()), data.size());
}

static void write_entry(Bytes& out, const std::string& rel, char type, uint64_t size,
                        uint64_t mode, const std::string& link, const Bytes& data) {
    std::string prefix, base;
    if (!split_ustar_name(rel, prefix, base)) {
        write_longname(out, rel);
        prefix.clear();
        base = rel.size() > 100 ? rel.substr(rel.size() - 100) : rel;
    }
    write_header_fixed(out, base, prefix, type, size, mode, link);
    if (type == '0') append_data(out, data.data(), data.size());
}

static bool tar_walk(const fs::path& dir, const std::string& rel, Bytes& out) {
    std::error_code ec;
    std::vector<fs::directory_entry> entries;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
        entries.push_back(*it);
    if (ec) return false;
    std::sort(entries.begin(), entries.end(), [](const fs::directory_entry& a, const fs::directory_entry& b) {
        return a.path().filename().string() < b.path().filename().string();
    });
    for (const auto& e : entries) {
        std::string name = e.path().filename().string();
        std::string childrel = rel.empty() ? name : rel + "/" + name;
        auto st = fs::symlink_status(e.path(), ec);
        if (ec || !fs::exists(st)) continue;
        uint64_t mode = static_cast<uint64_t>(st.permissions());
        if (fs::is_symlink(st)) {
            std::string target = fs::read_symlink(e.path(), ec).generic_string();
            if (ec) return false;
            write_entry(out, childrel, '2', 0, mode, target, {});
        } else if (fs::is_directory(st)) {
            write_entry(out, childrel, '5', 0, mode, "", {});
            if (!tar_walk(e.path(), childrel, out)) return false;
        } else if (fs::is_regular_file(st)) {
            Bytes data;
            if (!read_file(e.path().string(), data)) return false;
            write_entry(out, childrel, '0', data.size(), mode, "", data);
        }
    }
    return true;
}

static bool tar_dir(const std::string& dir, Bytes& out) {
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) return false;
    out.clear();
    if (!tar_walk(fs::path(dir), "", out)) return false;
    out.resize(out.size() + 1024, 0);
    return true;
}

static bool path_is_safe(const std::string& s) {
    if (s.empty() || s[0] == '/') return false;
    size_t i = 0;
    while (i <= s.size()) {
        size_t j = s.find('/', i);
        std::string comp = s.substr(i, (j == std::string::npos ? s.size() : j) - i);
        if (comp == "..") return false;
        if (j == std::string::npos) break;
        i = j + 1;
    }
    return true;
}

static void parse_pax(const char* d, size_t n, std::string& path_out) {
    size_t i = 0;
    while (i < n) {
        size_t sp = i;
        while (sp < n && d[sp] != ' ') ++sp;
        if (sp >= n) break;
        std::string lenstr(d + i, sp - i);
        size_t len = std::strtoull(lenstr.c_str(), nullptr, 10);
        if (len == 0 || i + len > n || i + len <= sp) break;
        size_t eq = sp + 1;
        size_t end = i + len;
        while (eq < end && d[eq] != '=') ++eq;
        if (eq < end) {
            std::string key(d + sp + 1, eq - (sp + 1));
            size_t vbegin = eq + 1;
            size_t vend = end;
            if (vend > vbegin && d[vend - 1] == '\n') --vend;
            if (key == "path") path_out.assign(d + vbegin, vend - vbegin);
        }
        i += len;
    }
}

static bool untar_bytes(const Bytes& tar, const std::string& dest) {
    std::error_code ec;
    fs::create_directories(dest, ec);
    std::vector<std::pair<fs::path, uint64_t>> dir_modes;
    std::string longname, pax_path;
    size_t p = 0;
    while (p + 512 <= tar.size()) {
        const char* h = reinterpret_cast<const char*>(tar.data() + p);
        bool zero = true;
        for (int i = 0; i < 512; ++i) if (h[i]) { zero = false; break; }
        if (zero) break;
        char type = h[156];
        uint64_t size = 0, mode = 0;
        get_octal(h + 124, 12, size);
        get_octal(h + 100, 8, mode);
        std::string name(h, ::strnlen(h, 100));
        std::string prefix(h + 345, ::strnlen(h + 345, 155));
        if (!prefix.empty()) name = prefix + "/" + name;
        std::string link(h + 157, ::strnlen(h + 157, 100));
        p += 512;
        size_t blocks = (size + 511) / 512;
        if (p + blocks * 512 > tar.size()) return false;
        if (type == 'L') {
            if (size && p + size <= tar.size())
                longname.assign(reinterpret_cast<const char*>(tar.data() + p),
                                ::strnlen(reinterpret_cast<const char*>(tar.data() + p), size));
            p += blocks * 512;
            continue;
        }
        if (type == 'x') {
            if (size && p + size <= tar.size())
                parse_pax(reinterpret_cast<const char*>(tar.data() + p), size, pax_path);
            p += blocks * 512;
            continue;
        }
        std::string use = !longname.empty() ? longname : (!pax_path.empty() ? pax_path : name);
        longname.clear();
        pax_path.clear();
        if (!path_is_safe(use)) return false;
        fs::path out = fs::path(dest) / use;
        if (type == '5') {
            fs::create_directories(out, ec);
            dir_modes.emplace_back(out, mode);
        } else if (type == '2') {
            fs::create_directories(out.parent_path(), ec);
            fs::remove(out, ec);
            fs::create_symlink(link, out, ec);
            if (ec) return false;
        } else if (type == '1') {
            if (!path_is_safe(link)) return false;
            fs::create_directories(out.parent_path(), ec);
            fs::remove(out, ec);
            fs::create_hard_link(fs::path(dest) / link, out, ec);
            if (ec) return false;
        } else if (type == '0' || type == '\0') {
            fs::create_directories(out.parent_path(), ec);
            fs::remove(out, ec);
            std::ofstream f(out, std::ios::binary);
            if (!f) return false;
            if (size) f.write(reinterpret_cast<const char*>(tar.data() + p), std::streamsize(size));
            f.close();
            if (!f) return false;
            fs::permissions(out, static_cast<fs::perms>(mode & 07777), fs::perm_options::replace, ec);
        }
        p += blocks * 512;
    }
    for (const auto& [path, mode] : dir_modes)
        fs::permissions(path, static_cast<fs::perms>(mode & 07777),
                        fs::perm_options::replace, ec);
    return true;
}


static int dpac_level() {
    const char* e = std::getenv("DPAC_LEVEL");
    if (!e || !*e) return 22;
    int v = std::atoi(e);
    if (v < 1) v = 1;
    if (v > 22) v = 22;
    return v;
}

static bool zstd_compress(const Bytes& src, Bytes& dst) {
    ZSTD_CCtx* c = ZSTD_createCCtx();
    if (!c) return false;
    int level = dpac_level();
    ZSTD_CCtx_setParameter(c, ZSTD_c_compressionLevel, level);
    ZSTD_CCtx_setParameter(c, ZSTD_c_windowLog, 27);
    ZSTD_CCtx_setParameter(c, ZSTD_c_enableLongDistanceMatching, level >= 10 ? 1 : 0);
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


struct Archive {
    uint16_t flags = 0;
    uint64_t original_size = 0;
    std::vector<uint32_t> logical;        
    struct Unique { uint32_t raw_size; std::array<uint8_t,16> hash; };
    std::vector<Unique> unique;
    Bytes payload;                        
    uint64_t payload_raw_size = 0;
};

static bool pack(const std::string& dir, const std::string& out_path) {
    Bytes tar;
    if (!tar_dir(dir, tar)) { std::cerr << "dpac: could not tar " << dir << "\n"; return false; }

    dpa::FastCdc cdc; 
    std::vector<size_t> cuts = cdc.split(tar.data(), tar.size());

    Archive a;
    a.flags = 0;
    a.original_size = tar.size();

    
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

static bool list_archive(const std::string& in_path) {
    Bytes in;
    if (!read_file(in_path, in)) { std::cerr << "dpac: could not read " << in_path << "\n"; return false; }
    Archive a;
    if (!parse_archive(in, a)) return false;
    Bytes tar;
    if (!reconstruct(a, tar)) return false;
    size_t p = 0;
    std::string longname, pax_path;
    while (p + 512 <= tar.size()) {
        const char* h = reinterpret_cast<const char*>(tar.data() + p);
        bool zero = true;
        for (int i = 0; i < 512; ++i) if (h[i]) { zero = false; break; }
        if (zero) break;
        char type = h[156];
        uint64_t size = 0, mode = 0;
        get_octal(h + 124, 12, size);
        get_octal(h + 100, 8, mode);
        std::string name(h, ::strnlen(h, 100));
        std::string prefix(h + 345, ::strnlen(h + 345, 155));
        if (!prefix.empty()) name = prefix + "/" + name;
        std::string link(h + 157, ::strnlen(h + 157, 100));
        p += 512;
        size_t blocks = (size + 511) / 512;
        if (p + blocks * 512 > tar.size()) return false;
        if (type == 'L') {
            if (size && p + size <= tar.size())
                longname.assign(reinterpret_cast<const char*>(tar.data() + p),
                                ::strnlen(reinterpret_cast<const char*>(tar.data() + p), size));
            p += blocks * 512;
            continue;
        }
        if (type == 'x') {
            if (size && p + size <= tar.size())
                parse_pax(reinterpret_cast<const char*>(tar.data() + p), size, pax_path);
            p += blocks * 512;
            continue;
        }
        std::string use = !longname.empty() ? longname : (!pax_path.empty() ? pax_path : name);
        longname.clear();
        pax_path.clear();
        char t = (type == '5') ? 'd' : (type == '2' ? 'l' : (type == '0' || type == '\0' ? '-' : '?'));
        std::cout << t << " " << std::oct << (mode & 07777) << std::dec << " " << size << " " << use;
        if (type == '2') std::cout << " -> " << link;
        std::cout << "\n";
        p += blocks * 512;
    }
    return true;
}

static bool info(const std::string& in_path) {
    Bytes in;
    if (!read_file(in_path, in)) { std::cerr << "dpac: could not read " << in_path << "\n"; return false; }
    Archive a;
    if (!parse_archive(in, a)) return false;
    double cr = a.payload.size() ? double(a.payload_raw_size) / double(a.payload.size()) : 0;
    double dedup = a.payload_raw_size ? double(a.original_size) / double(a.payload_raw_size) : 0;
    std::cout << "file:            " << in_path << "\n"
              << "original_size:   " << a.original_size << "\n"
              << "stored_size:     " << in.size() << "\n"
              << "chunks:          " << a.logical.size() << "\n"
              << "unique_chunks:   " << a.unique.size() << "\n"
              << "payload_raw:     " << a.payload_raw_size << "\n"
              << "payload_cmp:     " << a.payload.size() << "\n"
              << "codec:           " << ((a.flags & kFlagStored) ? "stored" : "zstd") << "\n";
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
        "  dpac list   <in.dpm>\n"
        "  dpac verify <in.dpm>\n";
    return 2;
}

int main(int argc, char** argv) {
    if (argc < 3) return usage();
    std::string cmd = argv[1];
    if (cmd == "pack" && argc == 4) return pack(argv[2], argv[3]) ? 0 : 1;
    if (cmd == "unpack" && argc == 4) return unpack(argv[2], argv[3]) ? 0 : 1;
    if (cmd == "info" && argc == 3) return info(argv[2]) ? 0 : 1;
    if (cmd == "list" && argc == 3) return list_archive(argv[2]) ? 0 : 1;
    if (cmd == "verify" && argc == 3) return verify(argv[2]) ? 0 : 1;
    return usage();
}
