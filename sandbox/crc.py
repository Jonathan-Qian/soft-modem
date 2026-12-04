from bitarray import bitarray

# 3GPP TS 38.212 Section 5.1 Generator Polynomials (MSB to LSB)
CRC_POLYNOMIALS = {
    # D^24 + D^23 + D^18 + D^17 + D^14 + D^11 + D^10 + D^7 + D^6 + D^5 + D^4 + D^3 + D + 1
    "CRC24A": bitarray("1100001100100110011111011"),
    # D^24 + D^23 + D^6 + D^5 + D + 1
    "CRC24B": bitarray("1100000000000000001100011"),
    # D^24 + D^23 + D^21 + D^20 + D^17 + D^15 + D^13 + D^12 + D^8 + D^4 + D^2 + D + 1
    "CRC24C": bitarray("1101100101011000100010111"),
    # D^16 + D^12 + D^5 + 1
    "CRC16":  bitarray("10001000000100001"),
    # D^11 + D^10 + D^9 + D^5 + 1
    "CRC11":  bitarray("111000100001"),
    # D^6 + D^5 + 1
    "CRC6":   bitarray("1100001"),
}


def compute_3gpp_crc(bits: bitarray | str, crc_type: str = "CRC24A") -> bitarray:
    """
    Calculates 3GPP CRC parity bits using bitarray slice XOR operations.

    Args:
        bits: Input bitarray or binary string ('1011...').
        crc_type: One of 'CRC24A', 'CRC24B', 'CRC24C', 'CRC16', 'CRC11', 'CRC6'.

    Returns:
        bitarray containing the L calculated CRC parity bits.
    """
    if crc_type not in CRC_POLYNOMIALS:
        raise ValueError(f"Unsupported CRC type '{crc_type}'. Choose from {list(CRC_POLYNOMIALS.keys())}")

    data = bitarray(bits) if isinstance(bits, str) else bits.copy()
    poly = CRC_POLYNOMIALS[crc_type]
    poly_len = len(poly)
    crc_len = poly_len - 1
    msg_len = len(data)

    # Append L zero bits for modulo-2 polynomial division
    data.extend(bitarray(crc_len))  # bitarray(N) initializes N zeros

    # Fast C-level slice XOR loop
    for i in range(msg_len):
        if data[i]:
            data[i : i + poly_len] ^= poly

    return data[-crc_len:]


def attach_crc(bits: bitarray | str, crc_type: str = "CRC24A") -> bitarray:
    """Returns a new bitarray with the calculated CRC parity bits appended."""
    data = bitarray(bits) if isinstance(bits, str) else bits.copy()
    return data + compute_3gpp_crc(data, crc_type)


def check_crc(received_bits: bitarray | str, crc_type: str = "CRC24A") -> bool:
    """Validates a received bitarray (payload + CRC). Returns True if remainder is all zeros."""
    remainder = compute_3gpp_crc(received_bits, crc_type)
    return not remainder.any()


if __name__ == "__main__":
    payload = bitarray("11000000100100000111")

    for name in CRC_POLYNOMIALS:
        parity = compute_3gpp_crc(payload, name)
        tx_block = attach_crc(payload, name)
        is_valid = check_crc(tx_block, name)

        print(f"{name:<6} | Parity: {parity.to01():<24} | Valid: {is_valid}")
