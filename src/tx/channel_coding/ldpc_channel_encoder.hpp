#ifndef LDPC_CHANNEL_ENCODER_HPP
#define LDPC_CHANNEL_ENCODER_HPP

#include <array>
#include <cstdint>
#include "ldpc_base_graphs.hpp"
#include "ldpc_lifting_sizes.hpp"
#include "../../bit_array.hpp"

class LDPCChannelEncoder {
private:
    BaseGraph& bg;
    LiftingSizeInfo& lifting_size_info;

    // BUFFERS
    /* 3264 = 68 * 384 / 8
     * The number of columns is at most 68 (max(22, 10)).
     * The lifting size is at most 384.
     * There are 8 bits in a uint8_t (byte).
     */
    std::array<uint8_t, 3264> cw_buffer{};
    // Same buffer for base graph 1 and 2 so at most 316 (max(316, 197)) non-zero elements.
    std::array<uint16_t, 316> reduced_shifts_buffer{};

    void encode(const PackedBitArray& tb, PackedBitArray& out, float code_rate);
public:
        
};

#endif // LDPC_CHANNEL_ENCODER_HPP
