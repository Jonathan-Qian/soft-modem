/*
 * Implementation of CRC as defined in 3GPP TS 38.212 5.1.
 */

#ifndef CRC_ENGINE_HPP
#define CRC_ENGINE_HPP

#include <cstdint>
#include <cstddef>
#include <array>
#include <type_traits>

namespace crc {
template <size_t width>
using crc_t = typename std::conditional_t<width <= 8, uint8_t, typename std::conditional_t<width <= 16, uint16_t, uint32_t>>;

template <size_t w>
struct CRCTable {
    static_assert(w >= 1 && w <= 32);

    static constexpr size_t width = w;
    using value_type = crc_t<w>;
    static constexpr size_t table_size = 256;
    std::array<value_type, table_size> data{};
    value_type polynomial = 0;

    constexpr value_type operator[](size_t idx) const { return data[idx]; }
};

template <size_t width, crc_t<width> poly>
consteval CRCTable<width> generate_table() {
    using T = crc_t<width>;
    CRCTable<width> tbl{};
    tbl.polynomial = poly;
    constexpr T mask = (width == 32) ? 0xFFFFFFFFU : static_cast<T>((1U << width) - 1U);
    constexpr T top_bit = static_cast<T>(1U << (width - 1));

    if constexpr (width < 8) {
        for (uint32_t byte = 0; byte < 256; ++byte) {
            T crc = 0;

            for (int bit = 0; bit < 8; ++bit) {
                const bool input_bit = (byte & (0x80U >> bit)) != 0;
                const bool feedback = ((crc & top_bit) != 0) != input_bit;
                crc = static_cast<T>(crc << 1) & mask;

                if (feedback) {
                    crc = static_cast<T>(crc ^ poly) & mask;
                }
            }

            tbl.data[byte] = crc;
        }
    }
    else {
        for (uint32_t i = 0; i < 256; i++) {
            T crc = static_cast<T>(i << (width - 8));

            for (int bit = 0; bit < 8; bit++) {
                crc = (crc & top_bit) ? static_cast<T>((crc << 1) ^ poly) & mask : static_cast<T>(crc << 1) & mask;
            }

            tbl.data[i] = crc;
        }
    }
    
    return tbl;
}

inline constexpr auto CRC6   = generate_table< 6, 0x21U>();
inline constexpr auto CRC11  = generate_table<11, 0x621U>();
inline constexpr auto CRC16  = generate_table<16, 0x1021U>();
inline constexpr auto CRC24A = generate_table<24, 0x864CFBU>();
inline constexpr auto CRC24B = generate_table<24, 0x800063U>();
inline constexpr auto CRC24C = generate_table<24, 0xB2B117U>();

template <size_t width>
constexpr crc_t<width> compute(const CRCTable<width>& table, const uint8_t* data, size_t byte_length) {
    using T = crc_t<width>;
    constexpr T mask = (width == 32) ? 0xFFFFFFFFU : static_cast<T>((1U << width) - 1U);
    T crc = 0;

    for (size_t i = 0; i < byte_length; i++) {
        if constexpr (width < 8) {
            const uint8_t index = static_cast<uint8_t>((crc << (8 - width)) ^ data[i]);
            crc = table[index];
        }
        else {
            const uint8_t index = static_cast<uint8_t>((crc >> (width - 8)) ^ data[i]);
            crc = static_cast<T>(((crc << 8) ^ table[index]) & mask);
        }
    }

    return crc;
}

template <size_t width>
constexpr crc_t<width> compute_bits(const CRCTable<width>& table, const uint8_t* data, size_t bit_length) {
    using T = crc_t<width>;
    constexpr T mask = (width == 32) ? 0xFFFFFFFFU : static_cast<T>((1U << width) - 1U);
    constexpr T top_bit = static_cast<T>(1U << (width - 1));
    const size_t full_bytes = bit_length / 8;
    T crc = compute(table, data, full_bytes);

    if (const size_t remaining_bits = bit_length % 8; remaining_bits != 0) {
        const uint8_t tail = data[full_bytes];

        for (size_t bit = 0; bit < remaining_bits; ++bit) {
            const bool input_bit = (tail & (0x80U >> bit)) != 0;
            const bool feedback = ((crc & top_bit) != 0) != input_bit;
            crc = static_cast<T>(crc << 1) & mask;

            if (feedback) {
                crc = static_cast<T>(crc ^ table.polynomial) & mask;
            }
        }
    }

    return crc;
}
} // namespace crc

#endif // CRC_ENGINE_HPP
