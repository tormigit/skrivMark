#pragma once
#include <cstdint>

// Colours as 0xRRGGBB. The editor, the window and the preview all use these.
struct Theme {
    uint32_t bg, card, raised, line, text, muted, accent, onAccent, accentLine, blue, terracotta, overdue;
};
inline constexpr Theme kDark{0x121518, 0x1a1e22, 0x22272c, 0x2b3136, 0xe7e9e4, 0x98a19a,
                             0xa7b98e, 0x18200f, 0x3d4a33, 0x7fa3b8, 0xd58a6c, 0xe59a8c};
inline constexpr Theme kLight{0xf4f3ee, 0xffffff, 0xecebe4, 0xe1e0d8, 0x1c211d, 0x5e665f,
                              0x55663f, 0xffffff, 0xc5d0b3, 0x3e6e8c, 0xa4502c, 0xb3412f};
