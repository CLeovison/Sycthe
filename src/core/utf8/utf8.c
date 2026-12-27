#include "utf8.h"

static u8 width(u32 cp)
{
    if (cp < 0x80) return 1;
    if (cp < 0x800) return 2;
    if (cp >= 0xd800 && cp <= 0xdfff) return 0;
    if (cp < 0x10000) return 3;
    return cp <= 0x10ffff ? 4 : 0;
}

UTF8 utf8_decode(const u8 *data, u64 available)
{
    if (!available) return (UTF8){0};
    u8 lead = data[0];
    if (lead < 0x80) return (UTF8){lead, 1};
    if (lead < 0xc2 || lead > 0xf4) return (UTF8){0};
    u8 size = lead < 0xe0 ? 2 : lead < 0xf0 ? 3 : 4;
    if (size > available) return (UTF8){0};
    u32 cp = lead & (0x7f >> size);
    for (u8 i = 1; i < size; i++)
    {
        if ((data[i] & 0xc0) != 0x80) return (UTF8){0};
        cp = (cp << 6) | (data[i] & 0x3f);
    }
    if (width(cp) != size) return (UTF8){0};
    return (UTF8){cp, size};
}

u8 utf8_encode(u8 out[4], u32 cp)
{
    static const u8 prefix[] = {0, 0, 0xc0, 0xe0, 0xf0};
    u8 size = width(cp);
    if (!size) return 0;
    for (u8 i = size - 1; i; i--)
    {
        out[i] = 0x80 | (cp & 0x3f);
        cp >>= 6;
    }
    out[0] = prefix[size] | cp;
    return size;
}

bool utf8_count(const u8 *data, u64 length, u64 *count)
{
    u64 n = 0;
    for (u64 i = 0; i < length; n++)
    {
        UTF8 decoded = utf8_decode(data + i, length - i);
        if (!decoded.bytes) return false;
        i += decoded.bytes;
    }
    *count = n;
    return true;
}
