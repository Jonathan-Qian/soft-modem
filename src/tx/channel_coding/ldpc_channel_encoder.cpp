#include <cassert>
#include "ldpc_channel_encoder.hpp"
#include "crc.hpp"

void LDPCChannelEncoder::encode(PackedBitArray& bits, float code_rate) {
    size_t tb_length = bits.size();

    // Base graph selection
    context.bg = tb_length <= 292 ||
        (tb_length <= 3824 && code_rate <= 0.67f) ||
        code_rate <= 0.25f ? ldpc_base_graph::bg2 : ldpc_base_graph::bg1; // 3GPP TS 38.212 6.2.2

    // TB CRC attachment
    uint8_t tb_crc_length = tb_length > 3824 ? 24 : 16;
    bits.append_bits(
        tb_crc_length == 24 ? 
            crc::compute(crc::CRC24A, bits.data(), bits.byte_count()) :
            crc::compute(crc::CRC16, bits.data(), bits.byte_count()),
        tb_crc_length
    );
    size_t tb_and_tb_crc_length = tb_length + tb_crc_length;

    uint16_t max_cb_length = context.bg.num == 1 ? 8448 : 3840;
    uint8_t cb_crc_length;
    uint32_t num_cbs;
    size_t all_cbs_and_cb_crcs_length;

    if (tb_and_tb_crc_length <= max_cb_length) {
        cb_crc_length = 0;
        num_cbs = 1;
        all_cbs_and_cb_crcs_length = tb_and_tb_crc_length;
    }
    else {
        cb_crc_length = 24;
        uint16_t den = max_cb_length - cb_crc_length;
        num_cbs = (tb_and_tb_crc_length + den - 1) / den; // equal to ceil(tb_and_tb_crc_length / den)
        all_cbs_and_cb_crcs_length = tb_and_tb_crc_length + num_cbs * cb_crc_length;
    }

    assert(all_cbs_and_cb_crcs_length % num_cbs == 0);

    size_t cb_and_cb_crc_length = all_cbs_and_cb_crcs_length / num_cbs;
    
    // Lifting size selection
    uint8_t usable_sys_cols;

    if (context.bg.num == 1)
        usable_sys_cols = 22;
    else if (tb_and_tb_crc_length > 640)
        usable_sys_cols = 10;
    else if (tb_and_tb_crc_length > 560)
        usable_sys_cols = 9;
    else if (tb_and_tb_crc_length > 192)
        usable_sys_cols = 8;
    else
        usable_sys_cols = 6;

    context.lifting_size_info = select_lifting_lut(cb_and_cb_crc_length / usable_sys_cols);
}

void LDPCChannelEncoder::rate_match() {

}
