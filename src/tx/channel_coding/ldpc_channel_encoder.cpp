#include <cassert>
#include "ldpc_channel_encoder.hpp"
#include "crc.hpp"
#include "ldpc_cyclic_block.hpp"

void LDPCChannelEncoder::encode(const PackedBitArray& tb, PackedBitArray& out, float code_rate) {
    // Base graph selection
    // Specified in 3GPP TS 38.212 6.2.2.
    const size_t tb_payload_length = tb.size();
    assert (tb_payload_length % 8 == 0);

    bg = tb_payload_length <= 292 ||
        (tb_payload_length <= 3824 && code_rate <= 0.67f) ||
        code_rate <= 0.25f ? ldpc_base_graph::bg2 : ldpc_base_graph::bg1;

    // Other parameters
    // Specified in 3GPP TS 38.212 5.2.2, 6.2.1, and 7.2.1.
    const uint8_t tb_crc_length = tb_payload_length > 3824 ? 24 : 16;
    const size_t tb_payload_and_tb_crc_length = tb_payload_length + tb_crc_length;
    const uint16_t max_cb_length = bg.num == 1 ? 8448 : 3840;
    const bool needs_segmentation = tb_payload_and_tb_crc_length > max_cb_length;
    const uint8_t cb_crc_length = needs_segmentation ? 24 : 0;
    // We use an IILE here so that den does not appear outside the initialization of num_cbs.
    const uint32_t num_cbs = [&]() {
        const uint16_t den = max_cb_length - cb_crc_length;
        return needs_segmentation ? (tb_payload_and_tb_crc_length + den - 1) / den : 1; // equal to ceil(tb_and_tb_crc_length / den) when needs_segementation
    }();
    const size_t all_cb_payloads_and_cb_crcs_length = tb_payload_and_tb_crc_length + num_cbs * cb_crc_length;
    assert(all_cb_payloads_and_cb_crcs_length % num_cbs == 0);
    const uint16_t cb_payload_and_cb_crc_length = all_cb_payloads_and_cb_crcs_length / num_cbs;
    assert(cb_payload_and_cb_crc_length % 8 == 0);
    const uint16_t cb_payload_length = cb_payload_and_cb_crc_length - cb_crc_length;
    
    
    // Lifting size selection
    // Minimum value of Z in all sets of lifting sizes, denoted as Z_c, such that K_b * Z_c >= K',... in 3GPP TS 38.212 5.2.2.
    const uint8_t usable_sys_cols = (bg.num == 1) ? 22 :
                                    (tb_payload_and_tb_crc_length > 640) ? 10 :
                                    (tb_payload_and_tb_crc_length > 560) ?  9 :
                                    (tb_payload_and_tb_crc_length > 192) ?  8 : 6;

    lifting_size_info = select_lifting_lut((cb_payload_and_cb_crc_length + usable_sys_cols - 1) / usable_sys_cols); // equal to ceil(cb_and_cb_crc_length / usable_sys_cols)
    const uint16_t total_sys_bits = lifting_size_info.z_c * bg.num_sys_cols;

    // Base graph shift reduction
    // P_i,j = mod(V_i,j, Z_c) in 3GPP TS 38.212 5.3.2.
    const auto reduced_shifts = ldpc_base_graph::modulo_csc_shifts(bg, lifting_size_info.z_c, lifting_size_info.i_ls, reduced_shifts_buffer);

    // TB CRC
    // Specified in 3GPP TS 38.212 6.2.2 and 7.2.1.
    const auto tb_crc = tb_crc_length == 24 ? 
        crc::compute(crc::CRC24A, tb.data(), tb.byte_count()) :
        crc::compute(crc::CRC16, tb.data(), tb.byte_count());

    size_t tb_byte_offset = 0;
    PackedBitArray codeword(cw_buffer); // num_bits is set to 0 by default which is appropriate because we are reusing the buffer
    const uint16_t num_initial_punctured_bits = 2 * lifting_size_info.z_c;
    
    for (int r = 0; r < num_cbs; ++r) {
        const bool is_last_cb = r + 1 == num_cbs;
        const uint16_t subspan_length = (is_last_cb ? cb_payload_length - tb_crc_length : cb_payload_length) / 8;

        codeword.load_from_bytes(tb.active_bytes().subspan(tb_byte_offset, subspan_length));
        tb_byte_offset += subspan_length; // move the offset to point to the bytes that need to be copied for the next code block
        // We can work with bytes for now because all the bit counts we are looking at here are still multiples of 8 (see the asserts above).

        // TB CRC attachment (see TB CRC)
        // Attach the TB CRC to the last code block.
        // The reason we do it here and not at the beginning is because there is nowhere to attach the TB CRC at that point (we keep tb const).
        // At this point, we can append it to codeword.
        if (is_last_cb) {
            codeword.append_bits(tb_crc, tb_crc_length);
        }

        // CB CRC attachment
        // Specified in 3GPP TS 38.212 5.2.2.
        if (cb_crc_length == 24) {
            const uint32_t cb_crc = crc::compute(crc::CRC24B, codeword.data(), codeword.byte_count());
            codeword.append_bits(cb_crc, 24);
        }

        // Filler bit insertion
        // Specified in 3GPP TS 38.212 5.2.2.
        // We represent the filler bits as 0 as needed for LDPC encoding and remember the range of indices they occupy so rate matching can discard them later.
        codeword.append_zero_bits(total_sys_bits - cb_payload_and_cb_crc_length);

        // With the range [filler_start, filler_end), we could skip appending zero bits completely since they are later discarded except for the fact that filler bits are treated as 0 in LDPC encoding.
        // We could still skip appending zero bits if we treat the range as implicit zeroes, but for the sake of keeping things simple, we will, for now, append zero bits.
        const uint16_t filler_start = cb_payload_and_cb_crc_length - num_initial_punctured_bits; // inclusive
        const uint16_t filler_end = total_sys_bits - num_initial_punctured_bits; // exclusive

        // LDPC encode
        // Generate N + 2Z_c - K parity bits such that the parity matrix H multipled with the codeword equals 0 in 3GPP TS 38.212 5.3.2.
        // We are solving for the codeword and H comes from the selected (lifted) base graph and circular permutation matrices.

        // Inner array size: the lifting size is at most 384 and divide by 8 bits per byte to get 48.
        // Outer array size: there are at most 46 rows in either base graph (max(46, 42)).
        std::array<std::array<uint8_t, 48>, 46> accumulated_shifted_sys_block_buffers{};

        for (size_t i = 0; i < bg.num_sys_cols; ++i) {
            const size_t cb_bit_offset = i * lifting_size_info.z_c;

            // We don't need to XOR columns that are comprised fully of filler bits (treated as 0) since XORing something with 0 does nothing.
            if (cb_bit_offset >= cb_payload_and_cb_crc_length) break;

            const auto col = ldpc_base_graph::csc_column(bg, reduced_shifts, i);
            const auto sys_block = CyclicBlock::from_packed(codeword.active_bytes(), i * lifting_size_info.z_c, lifting_size_info.z_c);

            for (size_t j = 0; j < col.rows.size(); ++j) {
                const auto row_idx = col.rows[j];
                const auto shift = col.shifts[j];

                sys_block.xor_rotated_into(accumulated_shifted_sys_block_buffers[row_idx], shift, lifting_size_info.z_c);
            }
        }


    }
}
