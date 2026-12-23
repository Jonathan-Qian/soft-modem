#include <cassert>
#include "ldpc_channel_encoder.hpp"
#include "crc.hpp"

void LDPCChannelEncoder::encode(PackedBitArray& bits, float code_rate) {
    // Base graph selection
    // Specified in 3GPP TS 38.212 6.2.2
    const size_t tb_length = bits.size();

    bg = tb_length <= 292 ||
        (tb_length <= 3824 && code_rate <= 0.67f) ||
        code_rate <= 0.25f ? ldpc_base_graph::bg2 : ldpc_base_graph::bg1;

    // TB CRC attachment
    // Specific in 3GPP TS 38.212 6.2.1 and 7.2.1
    const uint8_t tb_crc_length = tb_length > 3824 ? 24 : 16;

    bits.append_bits(
        tb_crc_length == 24 ? 
            crc::compute(crc::CRC24A, bits.data(), bits.byte_count()) :
            crc::compute(crc::CRC16, bits.data(), bits.byte_count()),
        tb_crc_length
    );

    // Segmentation parameters
    // Specified in 3GPP TS 38.212 5.2.2
    const size_t tb_and_tb_crc_length = tb_length + tb_crc_length;
    const uint16_t max_cb_length = bg.num == 1 ? 8448u : 3840u;
    const bool needs_segmentation = tb_and_tb_crc_length > max_cb_length;
    const uint8_t cb_crc_length = needs_segmentation ? 24u : 0u;
    const uint16_t den = max_cb_length - cb_crc_length;
    const uint32_t num_cbs = needs_segmentation ? (tb_and_tb_crc_length + den - 1u) / den : 1u; // equal to ceil(tb_and_tb_crc_length / den) when needs_segementation
    const size_t all_cbs_and_cb_crcs_length = tb_and_tb_crc_length + num_cbs * cb_crc_length;
    assert(all_cbs_and_cb_crcs_length % num_cbs == 0);
    const size_t cb_and_cb_crc_length = all_cbs_and_cb_crcs_length / num_cbs;
    
    // Lifting size selection
    // Minimum value of Z in all sets of lifting sizes, denoted as Z_c, such that K_b * Z_c >= K',... in 3GPP TS 38.212 5.2.2
    const uint8_t usable_sys_cols = (bg.num == 1) ? 22u :
                                    (tb_and_tb_crc_length > 640) ? 10u :
                                    (tb_and_tb_crc_length > 560) ?  9u :
                                    (tb_and_tb_crc_length > 192) ?  8u : 6u;

    lifting_size_info = select_lifting_lut((cb_and_cb_crc_length + usable_sys_cols - 1u) / usable_sys_cols); // equal to ceil(cb_and_cb_crc_length / usable_sys_cols)

    const size_t cb_length = cb_and_cb_crc_length - cb_crc_length;
    assert(cb_length % 8 == 0);

    // Base graph shift reduction
    // P_i,j = mod(V_i,j, Z_c) in 3GPP TS 38.212 5.3.2
    const auto reduced_shifts = ldpc_base_graph::modulo_shifts(bg, lifting_size_info.z_c, lifting_size_info.i_ls, reduced_shifts_buffer);
}

void LDPCChannelEncoder::rate_match() {

}
