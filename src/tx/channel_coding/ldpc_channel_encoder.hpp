#ifndef LDPC_CHANNEL_ENCODER_HPP
#define LDPC_CHANNEL_ENCODER_HPP

#include <array>
#include <cstdint>
#include "ldpc_base_graphs.hpp"
#include "ldpc_lifting_sizes.hpp"
#include "../../bit_array.hpp"

class LDPCChannelEncoder {
private:
    const BaseGraph* bg;
    LiftingSizeInfo lifting_size_info;

    // BUFFERS
    /* 3264 = 68 * 384 / 8
     * The number of columns is at most 68 (max(22, 10)).
     * The lifting size is at most 384.
     * There are 8 bits in a uint8_t (byte).
     */
    std::array<uint8_t, 3264> cw_buffer{};
    // Same buffer for base graph 1 and 2 so at most 274 (max(274, 159)) CSC non-zero elements.
    std::array<uint16_t, ldpc_base_graph::bg1.csc_num_non_zero()> reduced_shifts_buffer{};

    void encode(const PackedBitArray& tb, PackedBitArray& out, float code_rate, size_t num_bits_available, uint8_t num_transmission_layers, uint8_t modulation_order, uint8_t redundancy_version);
public:
    LDPCChannelEncoder() = default;

    // placeholder
    void encode_tb(const PackedBitArray& tb, PackedBitArray& out, float code_rate) {
        encode(tb, out, code_rate, 0, 0, 0, 0);
    }
};

#endif // LDPC_CHANNEL_ENCODER_HPP
