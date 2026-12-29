#ifndef BIT_ARRAY_HPP
#define BIT_ARRAY_HPP

#include <bit>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <type_traits>

template <typename T>
concept BitArray = requires(T arr, const T carr, size_t idx, uint8_t bit) {
    { carr.size() } -> std::same_as<size_t>;
    { carr.empty() } -> std::same_as<bool>;
    { carr.get_bit(idx) } -> std::same_as<uint8_t>;
    { arr.set_bit(idx, bit) };
};

// Packed bit array (MSB-first: bit 0 is bit 7 of byte 0)
class PackedBitArray {
private:
    std::span<uint8_t> buffer;
    size_t num_bits = 0;

public:
    constexpr PackedBitArray() = default;
    constexpr explicit PackedBitArray(std::span<uint8_t> backing_buffer, size_t initial_bits = 0)
        : buffer(backing_buffer), num_bits(initial_bits) {
        assert(initial_bits <= capacity());
    }

    constexpr size_t size() const { return num_bits; }
    constexpr size_t capacity() const { return buffer.size() * 8; }
    constexpr bool empty() const { return num_bits == 0; }
    constexpr size_t byte_count() const { return (num_bits + 7) / 8; }
    constexpr void clear() { num_bits = 0; }

    constexpr void resize(size_t new_bit_len) {
        assert(new_bit_len <= capacity());
        num_bits = new_bit_len;
    }

    constexpr uint8_t get_bit(size_t idx) const {
        assert(idx < num_bits);
        const size_t byte_idx = idx >> 3;
        const size_t bit_shift = 7 - (idx & 7);

        return static_cast<uint8_t>((buffer[byte_idx] >> bit_shift) & 1U);
    }

    constexpr void set_bit(size_t idx, uint8_t val) {
        assert(idx < num_bits);
        const size_t byte_idx = idx >> 3;
        const size_t bit_shift = 7 - (idx & 7);
        const uint8_t mask = static_cast<uint8_t>(1U << bit_shift);

        if (val & 1U) {
            buffer[byte_idx] |= mask;
        }
        else {
            buffer[byte_idx] &= ~mask;
        }
    }

    constexpr void append_bit(uint8_t val) {
        assert(num_bits < capacity());
        const size_t idx = num_bits++;
        set_bit(idx, val);
    }

    // Appends the lowest width bits of val MSB-first (e.g., CRC-24A/B or CRC-16).
    constexpr void append_bits(uint64_t val, size_t width) {
        assert(width <= 64);
        assert(num_bits + width <= capacity());

        if (width == 0) return;

        const uint64_t masked = (width == 64) ? val : (val & ((1ULL << width) - 1ULL));
        size_t rem_bits = width;
        size_t byte_idx = num_bits >> 3;
        const size_t used_in_byte = num_bits & 7;

        if (used_in_byte > 0) {
            const size_t free_in_byte = 8 - used_in_byte;

            if (rem_bits <= free_in_byte) {
                const size_t shift = free_in_byte - rem_bits;
                const uint8_t clear_mask = static_cast<uint8_t>(~(((1U << rem_bits) - 1U) << shift));
                buffer[byte_idx] = static_cast<uint8_t>((buffer[byte_idx] & clear_mask) | (masked << shift));
                num_bits += width;
                return;
            }

            const size_t shift = rem_bits - free_in_byte;
            const uint8_t high_mask = static_cast<uint8_t>((1U << free_in_byte) - 1U);
            buffer[byte_idx] = static_cast<uint8_t>((buffer[byte_idx] & ~high_mask) | ((masked >> shift) & high_mask));
            rem_bits -= free_in_byte;
            ++byte_idx;
        }

        while (rem_bits >= 8) {
            rem_bits -= 8;
            buffer[byte_idx++] = static_cast<uint8_t>((masked >> rem_bits) & 0xFFULL);
        }

        if (rem_bits > 0) {
            const size_t shift = 8 - rem_bits;
            const uint8_t tail_mask = static_cast<uint8_t>((1U << rem_bits) - 1U);
            buffer[byte_idx] = static_cast<uint8_t>((masked & tail_mask) << shift);
        }

        num_bits += width;
    }

    constexpr void append_zero_bits(size_t count) {
        assert(count <= capacity() - num_bits);

        if (count == 0) return;

        size_t byte_idx = num_bits >> 3;
        const size_t used_in_byte = num_bits & 7;
        const size_t end_bit = num_bits + count;
        const size_t end_byte = ((end_bit - 1) >> 3) + 1;

        if (used_in_byte > 0) {
            const uint8_t keep_mask = static_cast<uint8_t>(0xFFU << (8 - used_in_byte));

            buffer[byte_idx] &= keep_mask;
            ++byte_idx;
        }

        if (byte_idx < end_byte) {
            const size_t zero_bytes = end_byte - byte_idx;

            if (std::is_constant_evaluated()) {
                for (size_t i = 0; i < zero_bytes; ++i) {
                    buffer[byte_idx + i] = 0;
                }
            }
            else {
                std::memset(buffer.data() + byte_idx, 0, zero_bytes);
            }
        }

        num_bits = end_bit;
    }

    // Appends count MSB-first packed bits from src (bit 0 = MSB of src[0]).
    constexpr void append_packed_bits(std::span<const uint8_t> src, size_t count) {
        assert(count <= src.size() * 8);
        assert(count <= capacity() - num_bits);

        if (count == 0) return;

        const size_t full_bytes = count >> 3;
        const size_t rem_bits = count & 7;
        const size_t used_in_byte = num_bits & 7;
        size_t byte_idx = num_bits >> 3;

        if (used_in_byte == 0) {
            if (full_bytes > 0) {
                if (std::is_constant_evaluated()) {
                    for (size_t i = 0; i < full_bytes; ++i) {
                        buffer[byte_idx + i] = src[i];
                    }
                }
                else {
                    std::memcpy(buffer.data() + byte_idx, src.data(), full_bytes);
                }

                byte_idx += full_bytes;
            }
            if (rem_bits > 0) {
                const uint8_t tail_mask = static_cast<uint8_t>(0xFFU << (8 - rem_bits));

                buffer[byte_idx] = static_cast<uint8_t>(src[full_bytes] & tail_mask);
            }

            num_bits += count;

            return;
        }

        const size_t free_in_byte = 8 - used_in_byte;
        const uint8_t keep_mask = static_cast<uint8_t>(0xFFU << free_in_byte);
        uint8_t carry = static_cast<uint8_t>(buffer[byte_idx] & keep_mask);

        for (size_t i = 0; i < full_bytes; ++i) {
            const uint8_t b = src[i];

            buffer[byte_idx++] = static_cast<uint8_t>(carry | (b >> used_in_byte));
            carry = static_cast<uint8_t>(b << free_in_byte);
        }

        if (rem_bits > 0) {
            const uint8_t tail_mask = static_cast<uint8_t>(0xFFU << (8 - rem_bits));
            const uint8_t b = static_cast<uint8_t>(src[full_bytes] & tail_mask);

            buffer[byte_idx++] = static_cast<uint8_t>(carry | (b >> used_in_byte));

            if (rem_bits > free_in_byte) {
                buffer[byte_idx] = static_cast<uint8_t>(b << free_in_byte);
            }
        }
        else {
            buffer[byte_idx] = carry;
        }

        num_bits += count;
    }

    constexpr void load_from_bytes(std::span<const uint8_t> bytes) {
        assert(bytes.size() * 8 <= capacity());
        num_bits = bytes.size() * 8;

        if (!bytes.empty()) {
            if (std::is_constant_evaluated()) {
                for (size_t i = 0; i < bytes.size(); ++i) {
                    buffer[i] = bytes[i];
                }
            }
            else {
                std::memcpy(buffer.data(), bytes.data(), bytes.size());
            }
        }
    }

    // Zero-copy view of a byte-aligned sub-region (e.g., code block segmentation).
    constexpr PackedBitArray slice_bytes(size_t byte_offset, size_t slice_bits) {
        const size_t req_bytes = (slice_bits + 7) / 8;
        const size_t active = byte_count();
        assert(byte_offset <= active && req_bytes <= active - byte_offset);

        return PackedBitArray(buffer.subspan(byte_offset, req_bytes), slice_bits);
    }

    constexpr uint8_t* data() { return buffer.data(); }
    constexpr const uint8_t* data() const { return buffer.data(); }

    constexpr std::span<uint8_t> active_bytes() {
        return buffer.first(byte_count());
    }

    constexpr std::span<const uint8_t> active_bytes() const {
        return buffer.first(byte_count());
    }
};

// Unpacked bit array
class UnpackedBitArray {
private:
    std::span<uint8_t> bits_;

public:
    constexpr UnpackedBitArray() = default;
    constexpr explicit UnpackedBitArray(std::span<uint8_t> backing_bits)
        : bits_(backing_bits) {}

    constexpr size_t size() const { return bits_.size(); }
    constexpr bool empty() const { return bits_.empty(); }

    constexpr uint8_t get_bit(size_t idx) const {
        assert(idx < bits_.size());
        return bits_[idx];
    }

    constexpr void set_bit(size_t idx, uint8_t val) {
        assert(idx < bits_.size());
        bits_[idx] = val & 1U;
    }

    constexpr uint8_t& operator[](size_t idx) {
        assert(idx < bits_.size());
        return bits_[idx];
    }

    constexpr const uint8_t& operator[](size_t idx) const {
        assert(idx < bits_.size());
        return bits_[idx];
    }

    // O(1) zero-copy sub-slice (ideal for rate matching, interleaving, and QAM mapping).
    constexpr UnpackedBitArray slice(size_t offset, size_t count) const {
        assert(offset + count <= bits_.size());
        return UnpackedBitArray(bits_.subspan(offset, count));
    }

    constexpr std::span<uint8_t> span() { return bits_; }
    constexpr std::span<const uint8_t> span() const { return bits_; }
};

// Verify both types satisfy the BitArray interface.
static_assert(BitArray<PackedBitArray>);
static_assert(BitArray<UnpackedBitArray>);

namespace bit_array {
inline void unpack_bits(const PackedBitArray& from, UnpackedBitArray& to) {
    const size_t n = from.size();
    assert(to.size() >= n);

    const uint8_t* src = from.data();
    uint8_t* dst = to.span().data();
    const size_t full_words = n >> 6;

    for (size_t w = 0; w < full_words; ++w) {
        uint64_t word = 0;
        std::memcpy(&word, src + (w << 3), sizeof(uint64_t));

        if constexpr (std::endian::native == std::endian::little) {
            word = std::byteswap(word);
        }

        uint8_t* out = dst + (w << 6);

        for (size_t b = 0; b < 64; ++b) {
            out[b] = static_cast<uint8_t>((word >> (63 - b)) & 1ULL);
        }
    }

    const size_t rem_bits = n & 63;
    const size_t rem_full_bytes = rem_bits >> 3;
    const size_t byte_base = full_words << 3;
    const size_t bit_base = full_words << 6;

    for (size_t i = 0; i < rem_full_bytes; ++i) {
        const uint8_t byte = src[byte_base + i];
        uint8_t* out = dst + bit_base + (i << 3);

        for (size_t b = 0; b < 8; ++b) {
            out[b] = static_cast<uint8_t>((byte >> (7 - b)) & 1U);
        }
    }

    const size_t tail_bits = rem_bits & 7;
    if (tail_bits > 0) {
        const uint8_t tail_byte = src[byte_base + rem_full_bytes];
        uint8_t* out = dst + bit_base + (rem_full_bytes << 3);

        for (size_t b = 0; b < tail_bits; ++b) {
            out[b] = static_cast<uint8_t>((tail_byte >> (7 - b)) & 1U);
        }
    }
}

inline void pack_bits(const UnpackedBitArray& from, PackedBitArray& to) {
    const size_t n = from.size();
    assert(to.capacity() >= n);

    to.resize(n);
    uint8_t* dst = to.data();
    const uint8_t* src = from.span().data();
    const size_t full_words = n >> 6;

    for (size_t w = 0; w < full_words; ++w) {
        uint64_t word = 0;
        const uint8_t* in = src + (w << 6);

        for (size_t b = 0; b < 64; ++b) {
            word |= static_cast<uint64_t>(in[b] & 1U) << (63 - b);
        }

        if constexpr (std::endian::native == std::endian::little) {
            word = std::byteswap(word);
        }

        std::memcpy(dst + (w << 3), &word, sizeof(uint64_t));
    }

    const size_t rem_bits = n & 63;
    const size_t rem_full_bytes = rem_bits >> 3;
    const size_t byte_base = full_words << 3;
    const size_t bit_base = full_words << 6;

    for (size_t i = 0; i < rem_full_bytes; ++i) {
        uint8_t byte = 0;
        const uint8_t* in = src + bit_base + (i << 3);

        for (size_t b = 0; b < 8; ++b) {
            byte |= static_cast<uint8_t>((in[b] & 1U) << (7 - b));
        }

        dst[byte_base + i] = byte;
    }

    const size_t tail_bits = rem_bits & 7;

    if (tail_bits > 0) {
        uint8_t tail_byte = 0;
        const uint8_t* in = src + bit_base + (rem_full_bytes << 3);

        for (size_t b = 0; b < tail_bits; ++b) {
            tail_byte |= static_cast<uint8_t>((in[b] & 1U) << (7 - b));
        }

        dst[byte_base + rem_full_bytes] = tail_byte;
    }
}
} // namespace bit_array

#endif // BIT_ARRAY_HPP
