#include <cassert>
#include "ldpc_channel_encoder.hpp"
#include "crc.hpp"

void LDPCChannelEncoder::encode(PackedBitArray& bits, float code_rate) {
    const size_t tb_length = bits.size();

    // Base graph selection
    context.bg = tb_length <= 292 ||
        (tb_length <= 3824 && code_rate <= 0.67f) ||
        code_rate <= 0.25f ? ldpc_base_graph::bg2 : ldpc_base_graph::bg1; // 3GPP TS 38.212 6.2.2

    // TB CRC attachment
    const uint8_t tb_crc_length = tb_length > 3824 ? 24 : 16;
    bits.append_bits(
        tb_crc_length == 24 ? 
            crc::compute(crc::CRC24A, bits.data(), bits.byte_count()) :
            crc::compute(crc::CRC16, bits.data(), bits.byte_count()),
        tb_crc_length
    );

    // Segmentation parameters
    const size_t tb_and_tb_crc_length = tb_length + tb_crc_length;
    const uint16_t max_cb_length = context.bg.num == 1 ? 8448 : 3840;
    const bool needs_segmentation = tb_and_tb_crc_length > max_cb_length;
    const uint8_t cb_crc_length = needs_segmentation ? 24 : 0;
    const uint16_t den = max_cb_length - cb_crc_length;
    const uint32_t num_cbs = needs_segmentation ? (tb_and_tb_crc_length + den - 1) / den : 1; // equal to ceil(tb_and_tb_crc_length / den) when needs_segementation
    const size_t all_cbs_and_cb_crcs_length = tb_and_tb_crc_length + num_cbs * cb_crc_length;

    assert(all_cbs_and_cb_crcs_length % num_cbs == 0);

    const size_t cb_and_cb_crc_length = all_cbs_and_cb_crcs_length / num_cbs;
    
    // Lifting size selection
    const uint8_t usable_sys_cols = (context.bg.num == 1) ? 22 :
                                    (tb_and_tb_crc_length > 640) ? 10 :
                                    (tb_and_tb_crc_length > 560) ?  9 :
                                    (tb_and_tb_crc_length > 192) ?  8 : 6;

    context.lifting_size_info = select_lifting_lut(cb_and_cb_crc_length / usable_sys_cols);

    // Code block segmentation
    uint8_t total_lifted_sys_cols = context.bg.num == 1 ? 22 : 10;
    size_t cb_length = cb_and_cb_crc_length - cb_crc_length;
    uint8_t* bits_ptr = bits.data();

    if (num_cbs > 1) {
        assert(cb_length % 8 == 0);
        const size_t cb_bytes = cb_length / 8;

        for (int i = 0; i < num_cbs; ++i) {

        }
    }
}

void LDPCChannelEncoder::rate_match() {

}
