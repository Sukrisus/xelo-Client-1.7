#pragma once

// Item-only signatures from the supplied Java&Coffee 2.1.0 source. These are
// AArch64 byte patterns for the MCPE 1.26.70/1.26.71 layouts; the resolver
// refuses ambiguous matches instead of guessing a function address.
namespace cit::signatures {

inline constexpr const char* iconGetter =
    "0A ?? ?? F9 ?? ?? ?? ?? E9 03 01 2A E1 03 00 AA ?? ?? ?? F9 ?? ?? ?? ??";
inline constexpr const char* renderFrameKey =
    "?? ?? ?? D1 ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? 91 58 D0 3B D5 F3 03 08 AA F6 03 02 2A";
inline constexpr const char* resourceRead =
    "08 70 40 F9 03 00 41 B9 E0 03 08 AA 72 EF FF 17 08 70 40 F9 02 00 41 B9 E0 03 08 AA "
    "94 F1 FF 17 FF 83 01 D1 FD 7B 02 A9 F7 1B 00 F9 F6 57 04 A9 F4 4F 05 A9 FD 83 00 91 "
    "55 D0 3B D5 A9 16 40 F9 A9 83 1F F8 49 40 40 39 14 70 40 F9 13 00 41 B9 FF 03 00 39 "
    "FF 43 00 39 49 01 00 34 E0 03 00 91";
inline constexpr const char* containsTyped =
    "?? ?? ?? D1 ?? ?? ?? A9 ?? ?? ?? F9 ?? ?? ?? A9 ?? ?? ?? 91 55 D0 3B D5 "
    "F4 03 00 AA ?? ?? ?? 91 ?? ?? ?? F9 F3 03 03 2A ?? ?? ?? F8 ?? ?? ?? A9 ?? ?? ?? 91 "
    "?? ?? ?? 94";
inline constexpr const char* getCompound =
    "FF 03 01 D1 FD 7B 02 A9 F4 4F 03 A9 FD 83 00 91 54 D0 3B D5 F3 03 00 AA 00 20 00 91 "
    "88 16 40 F9 A8 83 1F F8 E1 8B 00 A9 E1 23 00 91 D0 3F 00 94 68 42 00 91 1F 01 00 EB "
    "A0 01 00 54 08 60 40 B9 09 E0 00 91 1F 29 00 71 20 01 9F 9A 88 16 40 F9 A9 83 5F F8 "
    "1F 01 09 EB 41 01 00 54 F4 4F 43 A9";
inline constexpr const char* getString =
    "?? ?? ?? D1 ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? 91 54 D0 3B D5 F3 03 00 AA ?? ?? ?? 91 "
    "?? ?? ?? F9 ?? ?? ?? F8 ?? ?? ?? A9 ?? ?? ?? 91 ?? ?? ?? 94 ?? ?? ?? 91 1F 01 00 EB "
    "?? ?? ?? ?? ?? ?? ?? B9 ?? ?? ?? 91 ?? ?? ?? 71 28 01 9F 9A ?? ?? ?? 14";
inline constexpr const char* getShort =
    "FF 03 01 D1 FD 7B 02 A9 F4 4F 03 A9 FD 83 00 91 54 D0 3B D5 F3 03 00 AA 00 20 00 91 "
    "88 16 40 F9 A8 83 1F F8 E1 8B 00 A9 E1 23 00 91 ?? ?? ?? ?? 68 42 00 91 1F 01 00 EB "
    "C0 00 00 54 08 60 40 B9 1F 09 00 71";
inline constexpr const char* getInt =
    "FF 03 01 D1 FD 7B 02 A9 F4 4F 03 A9 FD 83 00 91 54 D0 3B D5 F3 03 00 AA 00 20 00 91 "
    "88 16 40 F9 A8 83 1F F8 E1 8B 00 A9 E1 23 00 91 ?? ?? ?? ?? 68 42 00 91 1F 01 00 EB "
    "C0 00 00 54 08 60 40 B9 1F 0D 00 71";
inline constexpr const char* getList =
    "FF 03 01 D1 FD 7B 02 A9 F4 4F 03 A9 FD 83 00 91 54 D0 3B D5 F3 03 00 AA 00 20 00 91 "
    "88 16 40 F9 A8 83 1F F8 E1 8B 00 A9 E1 23 00 91 8E 3F 00 94";
inline constexpr const char* listSize =
    "09 A0 40 A9 08 01 09 CB 00 FD 43 D3 C0 03 5F D6 FD 7B BE A9 F3 0B 00 F9 FD 03 00 91 "
    "61 02 F8 37";
inline constexpr const char* listGetCompound =
    "E8 03 00 AA E0 03 1F AA E1 00 F8 37 08 A5 40 A9 29 01 08 CB 29 FD 43 D3 3F 01 01 6B "
    "4D 00 00 54";
inline constexpr const char* listGetString =
    "E8 03 00 AA ?? ?? ?? ?? 00 20 25 91 01 03 F8 37 08 A5 40 A9 29 01 08 CB 29 FD 43 D3 "
    "3F 01 01 6B";
inline constexpr const char* listGetString2671 =
    "E8 03 00 AA ?? ?? ?? ?? ?? ?? ?? ?? 01 03 F8 37 08 A5 40 A9 29 01 08 CB "
    "29 FD 43 D3 3F 01 01 6B ?? ?? ?? ?? 08 59 61 F8 28 02 00 B4 FD 7B BE A9 "
    "F4 4F 01 A9 FD 03 00 91 F4 03 08 AA F3 03 00 AA";
inline constexpr const char* citSetBindings =
    "FF 43 01 D1 FD 7B 02 A9 F5 1B 00 F9 F4 4F 04 A9 FD 83 00 91 55 D0 3B D5 F3 03 00 AA F4 03 01 AA A8 16 40 F9 A8 83 1F F8 28 88 40 39 1F 01 00 71 E8 17 9F 1A 08 10 00 39 E0 03 01 AA 28 00 40 F9 08 19 40 F9 00 01 3F D6 E0 00 00 36 E0 03 14 AA 65 76 B5 95 68 12 40 39 60 02 00 B9 E8 12 00 37";
inline constexpr const char* citSetBindings2671 =
    "FF 43 01 D1 FD 7B 02 A9 F5 1B 00 F9 F4 4F 04 A9 FD 83 00 91 55 D0 3B D5 "
    "F3 03 00 AA F4 03 01 AA A8 16 40 F9 A8 83 1F F8 28 88 40 39 1F 01 00 71 "
    "E8 17 9F 1A 08 10 00 39 E0 03 01 AA 28 00 40 F9";
inline constexpr const char* citCollectionProducer =
    "FF C3 03 D1 FD 7B 0B A9 F7 63 00 F9 F6 57 0D A9 F4 4F 0E A9 FD C3 02 91 56 D0 3B D5 F3 03 04 AA F4 03 01 AA C8 16 40 F9 A8 83 1F F8 15 04 40 F9 57 00 40 B9 E2 43 00 91 E0 03 15 AA F7 13 00 B9 08 0C 44 F8 08 09 40 F9 00 01 3F D6 20 11 00 36 A8 02 40 F9 E2 33 00 91 E0 03 15 AA E1 03 14 AA";
inline constexpr const char* citInventoryUpdate =
    "?? ?? ?? FC ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? 91 ?? ?? ?? D1 48 D0 3B D5 F4 03 01 AA F3 03 00 AA ?? ?? ?? F9 ?? ?? ?? F9";
inline constexpr const char* citSetCustomName =
    "?? ?? ?? D1 ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? A9 ?? ?? ?? 91 57 D0 3B D5 ?? ?? ?? F9 ?? ?? ?? F8 ?? ?? ?? F9 ?? ?? ?? ?? ?? ?? ?? F9 ?? ?? ?? ?? ?? ?? ?? 39";
inline constexpr const char* citPropertyStringSet =
    "FF 43 02 D1 FD 7B 04 A9 FA 67 05 A9 F8 5F 06 A9 F6 57 07 A9 F4 4F 08 A9 FD 03 01 91 5A D0 3B D5 F4 03 00 AA F7 03 03 AA 48 17 40 F9 F5 03 02 AA F6 03 01 AA A8 83 1F F8 08 18 40 B9 08 05 00 11 08 18 00 B9 00 20 00 91 B9 31 32 95 F3 03 00 AA CB 31 32 95 00 07 00 36 A1 92 FC D0 21 10 32 91";
inline constexpr const char* citPropertyStringSet2671 =
    "FF 43 02 D1 FD 7B 04 A9 FA 67 05 A9 F8 5F 06 A9 F6 57 07 A9 F4 4F 08 A9 "
    "FD 03 01 91 5A D0 3B D5 F4 03 00 AA F7 03 03 AA 48 17 40 F9 F5 03 02 AA "
    "F6 03 01 AA A8 83 1F F8 08 18 40 B9 08 05 00 11";
inline constexpr const char* citHudBind =
    "FF C3 03 D1 FD 7B 0A A9 FA 67 0B A9 F8 5F 0C A9 F6 57 0D A9 F4 4F 0E A9 FD 83 02 91 5A D0 3B D5 A9 05 85 52 F3 03 07 AA 48 17 40 F9 E9 27 A3 72 F4 03 06 AA F5 03 03 2A F7 03 01 AA F6 03 00 AA BF 00 09 6B A8 83 1F F8 A3 C3 1B B8 6D 04 00 54 88 DE 9A 52 48 79 A9 72 BF 00 08 6B CD 0F 00 54";
inline constexpr const char* citHudVisualStack =
    "FF 43 01 D1 FD 7B 02 A9 F6 57 03 A9 F4 4F 04 A9 FD 83 00 91 55 D0 3B D5 00 A0 00 91 F4 03 02 2A A8 16 40 F9 A8 83 1F F8 ?? ?? ?? 96";

}  // namespace cit::signatures
