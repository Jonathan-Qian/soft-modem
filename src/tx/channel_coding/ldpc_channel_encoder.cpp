#include <cassert>
#include <algorithm>
#include "ldpc_channel_encoder.hpp"
#include "crc.hpp"
#include "ldpc_cyclic_block.hpp"

void LDPCChannelEncoder::encode(const PackedBitArray& tb, PackedBitArray& out, float code_rate, size_t num_bits_available, uint8_t num_transmission_layers, uint8_t modulation_order, uint8_t redundancy_version) {
    // Base graph selection
    // Specified in 3GPP TS 38.212 6.2.2.
    const size_t tb_payload_length = tb.size();
    assert (tb_payload_length % 8 == 0);

    bg = tb_payload_length <= 292 ||
        (tb_payload_length <= 3824 && code_rate <= 0.67f) ||
        code_rate <= 0.25f ? &ldpc_base_graph::bg2 : &ldpc_base_graph::bg1;

    // Other parameters
    // Specified in 3GPP TS 38.212 5.2.2, 6.2.1, and 7.2.1.
    const uint8_t tb_crc_length = tb_payload_length > 3824 ? 24 : 16;
    const size_t tb_payload_and_tb_crc_length = tb_payload_length + tb_crc_length;
    const uint16_t max_cb_length = bg->num == 1 ? 8448 : 3840;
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
    const uint8_t usable_sys_cols = (bg->num == 1) ? 22 :
                                    (tb_payload_and_tb_crc_length > 640) ? 10 :
                                    (tb_payload_and_tb_crc_length > 560) ?  9 :
                                    (tb_payload_and_tb_crc_length > 192) ?  8 : 6;

    lifting_size_info = select_lifting_lut((cb_payload_and_cb_crc_length + usable_sys_cols - 1) / usable_sys_cols); // equal to ceil(cb_and_cb_crc_length / usable_sys_cols)
    const uint16_t total_sys_bits = lifting_size_info.z_c * bg->num_sys_cols;

    // Base graph shift reduction
    // P_i,j = mod(V_i,j, Z_c) in 3GPP TS 38.212 5.3.2.
    const auto reduced_shifts = ldpc_base_graph::modulo_csc_shifts(*bg, lifting_size_info.z_c, lifting_size_info.i_ls, reduced_shifts_buffer);

    // TB CRC
    // Specified in 3GPP TS 38.212 6.2.2 and 7.2.1.
    const auto tb_crc = tb_crc_length == 24 ? 
        crc::compute(crc::CRC24A, tb.data(), tb.byte_count()) :
        crc::compute(crc::CRC16, tb.data(), tb.byte_count());

    size_t tb_byte_offset = 0;
    PackedBitArray codeword(cw_buffer); // num_bits is set to 0 by default which is appropriate because we are reusing the buffer
    const uint16_t num_initial_punctured_bits = 2 * lifting_size_info.z_c;
    
    for (int r = 0; r < num_cbs; ++r) {
        {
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

        // Sum rotated systematic blocks per row (the left side of the parity equations).

        // Inner array size: the lifting size is at most 384 and divide by 8 bits per byte to get 48.
        // Outer array size: there are at most 46 rows in either base graph (max(46, 42)).
        std::array<std::array<uint8_t, 48>, 46> row_buffers{};

        for (size_t i = 0; i < bg->num_sys_cols; ++i) {
            const size_t cb_bit_offset = i * lifting_size_info.z_c;

            // We don't need to XOR columns that are comprised fully of filler bits (treated as 0) since XORing something with 0 does nothing.
            if (cb_bit_offset >= cb_payload_and_cb_crc_length) break;

            const auto col = ldpc_base_graph::csc_column(*bg, reduced_shifts, i);
            const auto sys_block = CyclicBlock::from_packed(codeword.active_bytes(), i * lifting_size_info.z_c, lifting_size_info.z_c);

            for (size_t j = 0; j < col.rows.size(); ++j) {
                const auto row_idx = col.rows[j];
                const auto shift = col.shifts[j];

                sys_block.xor_rotated_into(row_buffers[row_idx], shift, lifting_size_info.z_c);
            }
        }

        // Find p_0 using summed rotated systematic blocks s_0, s_1, s_2, and s_3, then inverse rotate.
        // p0 = s0 + s1 + s2 + s3 and inverse shift at (bg.num, k_b). k_b is num_sys_cols.
        
        // We can use s_1 in BG1 or s_2 in BG2 (hence [bg.num]) as a buffer for p0 because it won't be used outside of solving for p_0.
        auto& p0_buffer = row_buffers[bg->num];
        const uint16_t num_bytes = (lifting_size_info.z_c + 7) / 8;
        const auto p0_shifts = ldpc_base_graph::csc_column(*bg, reduced_shifts, bg->num_sys_cols);

        // These asserts should never trigger if ldpc_base_graphs.hpp matches the specification for base graphs in 3GPP TS 38.212 5.3.2.
        // We need these asserts because if the base graphs are wrong, the function can (probably?) still complete.
        assert(p0_shifts.rows[0] == 0);
        assert(p0_shifts.rows[1] == bg->num); // row 1 for BG1, row 2 for BG2
        assert(p0_shifts.rows[2] == 3);
        // The shift at (0, k_b) should equal the shift at (3, k_b).
        // Keep in mind that shifts[2] is actually the shift at row 3 since either row 1 and row 2 won't have a shift.
        assert(p0_shifts.shifts[0] == p0_shifts.shifts[2]);

        {
            auto& s = row_buffers;

            for (uint16_t b = 0; b < num_bytes; ++b) {
                p0_buffer[b] = s[0][b] ^ s[1][b] ^ s[2][b] ^ s[3][b];
            }

            const uint16_t inverse_shift = [&]() -> uint16_t {
                const auto p_rem = p0_shifts.shifts[1];

                return (p_rem == 0) ? 0 : (lifting_size_info.z_c - p_rem);
            }();

            assert(inverse_shift < lifting_size_info.z_c);

            // Inverse rotation
            // We only need to inverse rotate if there is a non-zero shift.
            if (inverse_shift != 0) {
                // Temporary CyclicBlock for inverse rotation.
                const auto p0_sum = CyclicBlock::from_bytes(p0_buffer, lifting_size_info.z_c);

                std::fill_n(p0_buffer.begin(), num_bytes, uint8_t{0}); // reinit p_buffer with zeroes
                p0_sum.xor_rotated_into(p0_buffer, inverse_shift, lifting_size_info.z_c);
            }
        }

        const auto p0 = CyclicBlock::from_bytes(p0_buffer, lifting_size_info.z_c); // p_0 as a CyclicBlock for rotations
        
        // Find p_1 using s_0 and p_0 and find p_3 using s_3 and p_0.
        // We find them at the same time because the shift at (0, k_b) and (3, k_b) are always the same.
        // p_1 = s_0 + p_0 and shift at (0, k_b).
        // p_3 = s_3 + p_0 and shift at (3, k_b).
        // Shift at (0, k_b) = shift at (3, k_b).
        auto& p1_buffer = row_buffers[0];
        auto& p3_buffer = row_buffers[3];

        // If the shift at (0, k_b) is 0, then there is no need for rotations and we can use plain XOR loops.
        if (const uint16_t p0_row_0_3_shift = p0_shifts.shifts[0]; p0_row_0_3_shift == 0) {
            for (uint16_t b = 0; b < num_bytes; ++b) {
                p1_buffer[b] ^= p0_buffer[b];
                p3_buffer[b] ^= p0_buffer[b];
            }
        }
        else {
            p0.xor_rotated_into(p1_buffer, p0_row_0_3_shift, lifting_size_info.z_c);
            p0.xor_rotated_into(p3_buffer, p0_row_0_3_shift, lifting_size_info.z_c);
        }

        const auto p1 = CyclicBlock::from_bytes(p1_buffer, lifting_size_info.z_c);
        const auto p3 = CyclicBlock::from_bytes(p3_buffer, lifting_size_info.z_c);

        // Find p_2 using s_2 and p_3 for BG1 or s_1 and p_1 for BG2.
        // p_2 = s_2 + p_3 for BG1 or p_2 = s_1 + p_1 for BG2.
        auto& p2_buffer = row_buffers[bg->num == 1 ? 2 : 1];

        // No rotation is needed because out of p_0, p_1, p_2, and p_3, only p_0 has non-zero shifts in the first four rows (i.e, the core parity submatrix), so we use a plain XOR loop instead of xor_rotated_into(). 
        // This is why we only got p0_shifts.
        {
            const auto& p3_or_p1_buffer = (bg->num == 1) ? p3_buffer : p1_buffer;

            for (uint16_t b = 0; b < num_bytes; ++b) {
                p2_buffer[b] ^= p3_or_p1_buffer[b];
            }
        }

        const auto p2 = CyclicBlock::from_bytes(p2_buffer, lifting_size_info.z_c);

        // Find p_n after p_3 using our solved p_0, p_1, p_2, and p_3 as well as s_n.
        // Every remaining row has terms only at p_0, p_1, p_2, and p_3's columns plus one unknown term that requires no rotation.
        // Except the last row, if this row's unknown term is p_n, the next row's unknown term is always p_n+1 (e.g., if a row has p_25 unknown, the next row has p_26 unknown).
        // This is a result of the identity submatrix at the lower-right side of the base graph.
        // That means we can XOR shifted p_0, p_1, p_2, and/or p_3 directly into the row buffer for s_n to get p_n.

        // Make p_0, p_1, p_2, and p_3 indexable by 0, 1, 2, and 3.
        const std::array<const CyclicBlock*, 4> core_parity_blocks = {&p0, &p1, &p2, &p3};
        // Also make their buffers indexable by 0, 1, 2, and 3 for plain XOR loops.
        const std::array<std::span<const uint8_t>, 4> core_parity_block_buffers = {
            p0_buffer, p1_buffer, p2_buffer, p3_buffer
        };

        for (size_t i = 0; i < 4; ++i) {
            // p_0, p_1, p_2, or p_3 CSC column where only the rows and shifts beyond row 3 are included.
            const auto& column = ldpc_base_graph::csc_ext_column(*bg, reduced_shifts, i);

            for (size_t j = 0; j < column.rows.size(); ++j) {
                assert(column.rows[j] >= 4 && column.rows[j] < bg->num_rows());

                const auto shift = column.shifts[j];
                auto& row_buffer = row_buffers[column.rows[j]];

                // Plain XOR loop if no rotation required.
                if (shift == 0) {
                    const auto core_parity_block_buffer = core_parity_block_buffers[i];

                    for (uint16_t b = 0; b < num_bytes; ++b) {
                        row_buffer[b] ^= core_parity_block_buffer[b];
                    }
                }
                else {
                    core_parity_blocks[i]->xor_rotated_into(row_buffer, shift, lifting_size_info.z_c);
                }
            }
        }

        // We need to manually append p_0, p_1, p_2, and p_3 because their order in row_buffers is not the same as the order they should be appended in.
        // We could also use a for loop on core_parity_block_buffers, but this is simpler.
        codeword.append_packed_bits(p0_buffer, lifting_size_info.z_c);
        codeword.append_packed_bits(p1_buffer, lifting_size_info.z_c);
        codeword.append_packed_bits(p2_buffer, lifting_size_info.z_c);
        codeword.append_packed_bits(p3_buffer, lifting_size_info.z_c);

        // Append all remaining parity blocks.
        // Since each row's unknown is one column right of the previous row's unknown, we can append all extension row buffers (i.e., starting from row 4) in order.
        for (size_t i = 4; i < bg->num_rows(); ++i) {
            codeword.append_packed_bits(row_buffers[i], lifting_size_info.z_c);
        }
    }
}
