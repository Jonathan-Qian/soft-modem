/*
 * Fast lifting size (Z_c) and lifting size set index (i_LS) lookup.
 * See 3GPP TS 38.212 Table 5.3.2-1.
 */

#ifndef LDPC_LIFTING_SIZES_HPP
#define LDPC_LIFTING_SIZES_HPP

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>

namespace detail {
struct LiftingSizeSet {
    const uint16_t* values;
    std::size_t count;
};

// Lifting size sets (i_LS = 0..7) (3GPP TS 38.212 Table 5.3.2-1)
inline constexpr uint16_t lifting_size_set_0[] = {2, 4, 8, 16, 32, 64, 128, 256};
inline constexpr uint16_t lifting_size_set_1[] = {3, 6, 12, 24, 48, 96, 192, 384};
inline constexpr uint16_t lifting_size_set_2[] = {5, 10, 20, 40, 80, 160, 320};
inline constexpr uint16_t lifting_size_set_3[] = {7, 14, 28, 56, 112, 224};
inline constexpr uint16_t lifting_size_set_4[] = {9, 18, 36, 72, 144, 288};
inline constexpr uint16_t lifting_size_set_5[] = {11, 22, 44, 88, 176, 352};
inline constexpr uint16_t lifting_size_set_6[] = {13, 26, 52, 104, 208};
inline constexpr uint16_t lifting_size_set_7[] = {15, 30, 60, 120, 240};

inline constexpr std::array<LiftingSizeSet, 8> lifting_size_sets = {{
    {lifting_size_set_0, sizeof(lifting_size_set_0) / sizeof(lifting_size_set_0[0])},
    {lifting_size_set_1, sizeof(lifting_size_set_1) / sizeof(lifting_size_set_1[0])},
    {lifting_size_set_2, sizeof(lifting_size_set_2) / sizeof(lifting_size_set_2[0])},
    {lifting_size_set_3, sizeof(lifting_size_set_3) / sizeof(lifting_size_set_3[0])},
    {lifting_size_set_4, sizeof(lifting_size_set_4) / sizeof(lifting_size_set_4[0])},
    {lifting_size_set_5, sizeof(lifting_size_set_5) / sizeof(lifting_size_set_5[0])},
    {lifting_size_set_6, sizeof(lifting_size_set_6) / sizeof(lifting_size_set_6[0])},
    {lifting_size_set_7, sizeof(lifting_size_set_7) / sizeof(lifting_size_set_7[0])},
}};

// Stored in read-only data (768 bytes)
constexpr std::array<uint16_t, 384> build_lifting_lut() {
    std::array<uint16_t, 384> lut{};

    for (uint16_t t = 1; t <= 384; ++t) {
        uint16_t best_z = UINT16_MAX;
        uint8_t best_ils = 0;

        for (uint8_t ils = 0; ils < lifting_size_sets.size(); ++ils) {
            const LiftingSizeSet& set = lifting_size_sets[ils];

            for (std::size_t i = 0; i < set.count; ++i) {
                const uint16_t z = set.values[i];

                if (z >= t && z < best_z) {
                    best_z = z;
                    best_ils = ils;
                    break; // Each set is sorted ascending
                }
            }
        }

        lut[t - 1] = static_cast<uint16_t>((best_z << 3) | best_ils);
    }

    return lut;
}

inline constexpr auto lifting_lut = build_lifting_lut();
} // namespace detail

struct LiftingSizeInfo {
    uint16_t z_c;
    uint8_t  i_ls;
};

inline constexpr LiftingSizeInfo select_lifting_lut(uint32_t min_z) {
    assert(min_z >= 1u && min_z <= 384u);

    const uint16_t packed = detail::lifting_lut[min_z - 1u];

    return {
        static_cast<uint16_t>(packed >> 3),
        static_cast<uint8_t>(packed & 0x7u)
    };
}

#endif
