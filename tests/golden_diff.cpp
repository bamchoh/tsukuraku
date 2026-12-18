// hml_golden_diff <expected.png> <actual.png> <diff.png>: are two pictures of a screen the same, pixel for pixel (#800)?
// Exit 0: the same (nothing written; a channel may differ by kSame). 1: they differ - diff.png is the expected picture, faded, with every pixel that
// differs in magenta, and a line says how many and where. 2: a file could not be read or written.
// It reads 8-bit RGB / RGBA PNGs without interlace: what hml_runtime --render writes (miniz), and what most tools
// write when they save such a picture again.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "miniz.h"

namespace {

// A colour channel that differs by this much or less is the same: the edges of a slanted line drawn by MSVC and by gcc
// differ by 1 of 255 now and then (the rounding of floating point; microgrid's power flow lines, #800).
constexpr int kSame = 2;

struct Picture { uint32_t w = 0, h = 0; std::vector<uint8_t> rgb; };

uint32_t be32(const uint8_t* p) { return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3]; }

bool read_file(const char* path, std::vector<uint8_t>& out)
{
    FILE* f = std::fopen(path, "rb");
    if(!f) return false;
    uint8_t buf[65536];
    size_t n;
    while((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.insert(out.end(), buf, buf + n);
    std::fclose(f);
    return true;
}

bool read_png(const char* path, Picture& pic, std::string& why)
{
    std::vector<uint8_t> d;
    if(!read_file(path, d)) { why = "cannot read"; return false; }
    static const uint8_t sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    if(d.size() < 8 || std::memcmp(d.data(), sig, 8) != 0) { why = "not a PNG"; return false; }
    std::vector<uint8_t> idat;
    int channels = 0;
    for(size_t p = 8; p + 12 <= d.size();) {
        const uint32_t len = be32(&d[p]);
        if(len > d.size() - p - 12) { why = "a chunk runs past the end"; return false; }
        const uint8_t* type = &d[p + 4];
        const uint8_t* data = &d[p + 8];
        if(std::memcmp(type, "IHDR", 4) == 0 && len >= 13) {
            pic.w = be32(data); pic.h = be32(data + 4);
            if(data[8] != 8 || (data[9] != 2 && data[9] != 6) || data[12] != 0) { why = "not 8-bit RGB / RGBA without interlace"; return false; }
            channels = data[9] == 6 ? 4 : 3;
            if(pic.w == 0 || pic.h == 0 || pic.w > 16384 || pic.h > 16384) { why = "size out of range"; return false; }
        }
        else if(std::memcmp(type, "IDAT", 4) == 0) idat.insert(idat.end(), data, data + len);
        else if(std::memcmp(type, "IEND", 4) == 0) break;
        p += 12 + size_t(len);
    }
    if(!channels) { why = "no IHDR"; return false; }
    const size_t stride = size_t(pic.w) * channels;
    size_t raw_len = 0;
    void* raw = tinfl_decompress_mem_to_heap(idat.data(), idat.size(), &raw_len, TINFL_FLAG_PARSE_ZLIB_HEADER);
    if(!raw || raw_len < (stride + 1) * pic.h) { if(raw) mz_free(raw); why = "the image data is cut short"; return false; }
    const uint8_t* r = static_cast<const uint8_t*>(raw);
    std::vector<uint8_t> cur(stride), prev(stride, 0);
    pic.rgb.resize(size_t(pic.w) * pic.h * 3);
    for(uint32_t y = 0; y < pic.h; y++) {
        const uint8_t filter = *r++;
        for(size_t i = 0; i < stride; i++) {
            const int a = i >= size_t(channels) ? cur[i - channels] : 0, b = prev[i], c = i >= size_t(channels) ? prev[i - channels] : 0;
            int v = r[i];
            switch(filter) {
                case 0: break;
                case 1: v += a; break;
                case 2: v += b; break;
                case 3: v += (a + b) / 2; break;
                case 4: { const int pp = a + b - c, pa = std::abs(pp - a), pb = std::abs(pp - b), pc = std::abs(pp - c);
                          v += (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c); break; }
                default: mz_free(raw); why = "unknown row filter"; return false;
            }
            cur[i] = uint8_t(v);
        }
        r += stride;
        for(uint32_t x = 0; x < pic.w; x++) std::memcpy(&pic.rgb[(size_t(y) * pic.w + x) * 3], &cur[size_t(x) * channels], 3);
        std::swap(cur, prev);
    }
    mz_free(raw);
    return true;
}

}  // namespace

int main(int argc, char** argv)
{
    if(argc != 4) { std::fprintf(stderr, "usage: %s <expected.png> <actual.png> <diff.png>\n", argv[0]); return 2; }
    Picture e, a;
    std::string why;
    if(!read_png(argv[1], e, why)) { std::printf("%s: %s\n", argv[1], why.c_str()); return 2; }
    if(!read_png(argv[2], a, why)) { std::printf("%s: %s\n", argv[2], why.c_str()); return 2; }
    if(e.w != a.w || e.h != a.h) {
        std::printf("the size differs: expected %ux%u, drawn %ux%u\n", e.w, e.h, a.w, a.h);
        return 1;
    }
    size_t n = 0;
    int most = 0;   // the largest difference of a colour channel
    uint32_t x0 = e.w, y0 = e.h, x1 = 0, y1 = 0;
    std::vector<uint8_t> out(e.rgb.size());
    for(uint32_t y = 0; y < e.h; y++)
        for(uint32_t x = 0; x < e.w; x++) {
            const size_t i = (size_t(y) * e.w + x) * 3;
            int d = 0;
            for(int c = 0; c < 3; c++) d = std::max(d, std::abs(int(e.rgb[i + c]) - int(a.rgb[i + c])));
            if(d > kSame) {
                n++;
                most = std::max(most, d);
                if(x < x0) x0 = x;
                if(y < y0) y0 = y;
                if(x > x1) x1 = x;
                if(y > y1) y1 = y;
                out[i] = 255; out[i + 1] = 0; out[i + 2] = 255;
            }
            else {
                const uint8_t g = uint8_t(160 + (e.rgb[i] * 3 + e.rgb[i + 1] * 6 + e.rgb[i + 2]) / 10 * 95 / 255);
                out[i] = out[i + 1] = out[i + 2] = g;
            }
        }
    if(n == 0) return 0;
    std::printf("%zu pixels differ, in x %u-%u, y %u-%u, by up to %d of 255\n", n, x0, x1, y0, y1, most);
    size_t len = 0;
    void* png = tdefl_write_image_to_png_file_in_memory(out.data(), int(e.w), int(e.h), 3, &len);
    FILE* f = png ? std::fopen(argv[3], "wb") : nullptr;
    const bool ok = f && std::fwrite(png, 1, len, f) == len;
    if(f) std::fclose(f);
    if(png) mz_free(png);
    if(!ok) { std::printf("cannot write %s\n", argv[3]); return 2; }
    return 1;
}
