#pragma once
// ---------------------------------------------------------------------------
// 极简 PNG 写出（zlib store 压缩块，无需第三方库）
// 用于 F12 / --shots 模式把帧缓冲保存成截图。
// ---------------------------------------------------------------------------
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace minipng
{
inline uint32_t crc32Update(uint32_t crc, const uint8_t* data, size_t len)
{
    static uint32_t table[256];
    static bool     init = false;
    if (!init)
    {
        for (uint32_t n = 0; n < 256; ++n)
        {
            uint32_t c = n;
            for (int k = 0; k < 8; ++k)
                c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            table[n] = c;
        }
        init = true;
    }
    for (size_t i = 0; i < len; ++i)
        crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
    return crc;
}

inline uint32_t adler32(const uint8_t* data, size_t len)
{
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < len; ++i)
    {
        a = (a + data[i]) % 65521;
        b = (b + a) % 65521;
    }
    return (b << 16) | a;
}

inline void putChunk(std::vector<uint8_t>& out, const char type[4], const uint8_t* data, size_t len)
{
    uint8_t buf[4];
    uint32_t L = uint32_t(len);
    buf[0] = uint8_t(L >> 24); buf[1] = uint8_t(L >> 16); buf[2] = uint8_t(L >> 8); buf[3] = uint8_t(L);
    out.insert(out.end(), buf, buf + 4);

    size_t start = out.size();
    out.insert(out.end(), type, type + 4);
    if (len && data)
        out.insert(out.end(), data, data + len);

    uint32_t crc = crc32Update(0xFFFFFFFFu, &out[start], 4 + len) ^ 0xFFFFFFFFu;
    buf[0] = uint8_t(crc >> 24); buf[1] = uint8_t(crc >> 16); buf[2] = uint8_t(crc >> 8); buf[3] = uint8_t(crc);
    out.insert(out.end(), buf, buf + 4);
}

// pixels: RGBA8, 行序为 OpenGL 的从下到上；flipY=true 时翻转成正常图片方向
inline bool writeRGBA(const std::string& path, const uint8_t* pixels, int w, int h, bool flipY = true)
{
    if (!pixels || w <= 0 || h <= 0)
        return false;

    std::vector<uint8_t> raw;
    raw.reserve(size_t(w * 4 + 1) * h);
    for (int y = 0; y < h; ++y)
    {
        int src = flipY ? (h - 1 - y) : y;
        raw.push_back(0);            // filter type 0
        const uint8_t* row = pixels + size_t(src) * w * 4;
        raw.insert(raw.end(), row, row + size_t(w) * 4);
    }

    std::vector<uint8_t> idat;
    idat.push_back(0x78);            // zlib header: CMF
    idat.push_back(0x01);            // FLG (no dict, fastest)
    size_t pos = 0;
    while (pos < raw.size())
    {
        size_t len = raw.size() - pos;
        if (len > 65535)
            len = 65535;
        bool  final = (pos + len >= raw.size());
        idat.push_back(final ? 1 : 0);
        idat.push_back(uint8_t(len >> 8));
        idat.push_back(uint8_t(len & 0xFF));
        uint16_t nlen = uint16_t(~len);
        idat.push_back(uint8_t(nlen >> 8));
        idat.push_back(uint8_t(nlen & 0xFF));
        idat.insert(idat.end(), raw.begin() + pos, raw.begin() + pos + len);
        pos += len;
    }
    uint32_t ad = adler32(raw.data(), raw.size());
    idat.push_back(uint8_t(ad >> 24));
    idat.push_back(uint8_t(ad >> 16));
    idat.push_back(uint8_t(ad >> 8));
    idat.push_back(uint8_t(ad));

    std::vector<uint8_t> file;
    const uint8_t sig[8] = { 0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A };
    file.insert(file.end(), sig, sig + 8);

    uint8_t ihdr[13];
    ihdr[0] = uint8_t(w >> 24); ihdr[1] = uint8_t(w >> 16); ihdr[2] = uint8_t(w >> 8); ihdr[3] = uint8_t(w);
    ihdr[4] = uint8_t(h >> 24); ihdr[5] = uint8_t(h >> 16); ihdr[6] = uint8_t(h >> 8); ihdr[7] = uint8_t(h);
    ihdr[8] = 8;   // bit depth
    ihdr[9] = 6;   // colour type RGBA
    ihdr[10] = 0;  // compression
    ihdr[11] = 0;  // filter
    ihdr[12] = 0;  // interlace
    putChunk(file, "IHDR", ihdr, 13);
    putChunk(file, "IDAT", idat.data(), idat.size());
    putChunk(file, "IEND", nullptr, 0);

    FILE* fp = std::fopen(path.c_str(), "wb");
    if (!fp)
        return false;
    bool ok = std::fwrite(file.data(), 1, file.size(), fp) == file.size();
    std::fclose(fp);
    return ok;
}
} // namespace minipng
