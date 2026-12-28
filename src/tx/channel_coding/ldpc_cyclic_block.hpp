/*
 * This class is used to store blocks that need to be rotated and XORed into other blocks.
 * It uses a double buffer (the elements in the buffer are followed by a copy of those elements) to make bit rotation extremely cheap at the expense of more memory usage.
 */

#ifndef LDPC_CYCLIC_BLOCK_HPP
#define LDPC_CYCLIC_BLOCK_HPP

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <span>

class CyclicBlock {
public:
    static constexpr CyclicBlock from_bytes(std::span<const uint8_t> src, uint16_t z_c) {
        const std::size_t n_bytes = (z_c + 7u) >> 3;

        assert(z_c >= 2 && z_c <= 384 && src.size() >= n_bytes);

        CyclicBlock blk;

        std::copy_n(src.data(), n_bytes, blk.data_.data());

        if (const unsigned rem = z_c & 7u; rem != 0) {
            blk.data_[n_bytes - 1] &= static_cast<uint8_t>(0xFFu << (8u - rem));
        }

        blk.mirror(z_c);

        return blk;
    }

    static constexpr CyclicBlock from_packed(std::span<const uint8_t> src, std::size_t bit_off, uint16_t z_c) {
        const std::size_t n_bytes = (z_c + 7u) >> 3;

        assert(z_c >= 2 && z_c <= 384);
        assert(src.size() >= ((bit_off + z_c + 7u) >> 3));

        CyclicBlock blk;

        const std::size_t byte_off = bit_off >> 3;
        const unsigned shift = static_cast<unsigned>(bit_off & 7u);

        if (shift == 0) {
            std::copy_n(src.data() + byte_off, n_bytes, blk.data_.data());
        }
        else {
            for (std::size_t i = 0; i < n_bytes; ++i) {
                const uint8_t hi = src[byte_off + i];
                // Avoid reading past src when the remaining bits fit entirely inside hi.
                const uint8_t lo = (byte_off + i + 1 < src.size()) ? src[byte_off + i + 1] : uint8_t{0};

                blk.data_[i] = static_cast<uint8_t>((hi << shift) | (lo >> (8u - shift)));
            }
        }

        if (const unsigned rem = z_c & 7u; rem != 0) {
            blk.data_[n_bytes - 1] &= static_cast<uint8_t>(0xFFu << (8u - rem));
        }

        blk.mirror(z_c);

        return blk;
    }

    constexpr void xor_rotated_into(std::span<uint8_t> dst, uint16_t p, uint16_t z_c) const {
        const std::size_t n_bytes = (z_c + 7u) >> 3;

        assert(z_c >= 2 && z_c <= 384 && p < z_c && dst.size() >= n_bytes);

        const std::size_t byte_off = p >> 3;
        const unsigned bit_off = p & 7u;

        for (std::size_t i = 0; i < n_bytes; ++i) {
            const uint8_t hi = data_[byte_off + i];
            const uint8_t lo = data_[byte_off + i + 1];

            dst[i] ^= static_cast<uint8_t>((hi << bit_off) | (lo >> (8u - bit_off)));
        }

        if (const unsigned rem = z_c & 7u; rem != 0) {
            dst[n_bytes - 1] &= static_cast<uint8_t>(0xFFu << (8u - rem));
        }
    }

private:
    // 2 * 384 bits (96 B) + 1 guard byte
    std::array<uint8_t, 97> data_{};

    constexpr CyclicBlock() = default;

    constexpr void mirror(uint16_t z_c) {
        const std::size_t n_bytes = (z_c + 7u) >> 3;
        const std::size_t dst_byte = z_c >> 3;
        const unsigned dst_bit = z_c & 7u;

        if (dst_bit == 0) {
            std::copy_n(data_.data(), n_bytes, data_.data() + n_bytes);

            return;
        }

        for (std::size_t i = n_bytes; i-- > 0;) {
            const uint8_t src = data_[i];

            data_[dst_byte + i] |= static_cast<uint8_t>(src >> dst_bit);
            data_[dst_byte + i + 1] |= static_cast<uint8_t>(src << (8u - dst_bit));
        }
    }
};

#endif // LDPC_CYCLIC_BLOCK_HPP
