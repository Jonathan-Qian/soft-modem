#ifndef LDPC_CHANNEL_ENCODER_HPP
#define LDPC_CHANNEL_ENCODER_HPP

#include <vector>
#include <cstdint>
#include "ldpc_base_graphs.hpp"
#include "ldpc_lifting_sizes.hpp"
#include "../../bit_array.hpp"

struct LDPCChannelCodingContext {
    std::vector<uint8_t>& bits;
    BaseGraph& bg;
    LiftingSizeInfo& lifting_size_info;
};

class LDPCChannelEncoder {
private:
    LDPCChannelCodingContext context;
    
    void encode(PackedBitArray& bits, float code_rate);
    void rate_match();

public:
        
};

#endif // LDPC_CHANNEL_ENCODER_HPP
