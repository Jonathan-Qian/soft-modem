from bitarray import bitarray
from bitarray.util import random_p
import math
from pathlib import Path
from crc import attach_crc

LIFTING_SIZES = []
BASE_TO_ILS = {2:0, 3:1, 5:2, 7:3, 9:4, 11:5, 13:6, 15:7}

def create_ls():
    lifting_sizes = []

    for i in [2, 3, 5, 7, 9, 11, 13, 15]:
        for j in range (8):
            ls = i << j

            if ls <= 384:
                lifting_sizes.append(ls)

    return sorted(lifting_sizes)

def encode(bits: bitarray, r: float):
    a = len(bits)

    bg = 2 if a <= 292 or (a <= 3824 and r <= 0.67) or r <= 0.25 else 1

    ltb = 24 if a > 3824 else 16

    bits = attach_crc(bits, "CRC24A" if ltb == 24 else "CRC16")
    b = a + ltb

    kcb = 8448 if bg == 1 else 3840

    if b <= kcb:
        lcb = 0
        c = 1
        b_prime = b
    else:
        lcb = 24
        c = math.ceil(b / (kcb - lcb))
        b_prime = b + c * lcb

    if (b_prime % c != 0):
        print("Invalid b_prime, c combination.")
        return
    
    k_prime = b_prime // c

    if bg == 1:
        kb = 22
    else:
        if b > 640:
            kb = 10
        elif b > 560:
            kb = 9
        elif b > 192:
            kb = 8
        else:
            kb = 6

    zc = next(z for z in LIFTING_SIZES if z * kb >= k_prime)

    temp = zc

    while (temp % 2 == 0) and (temp > 2):
        temp //= 2

    ils = BASE_TO_ILS[temp]

    k = zc * (22 if bg == 1 else 10)

    code_blocks = []

    data_bits_per_cb = k_prime - lcb

    for i in range(c):
        cb = bits[data_bits_per_cb * i : data_bits_per_cb * (i + 1)]

        if c > 1:
            cb = attach_crc(cb, "CRC24B")

        cb.extend([0] * (k - data_bits_per_cb - lcb))

        code_blocks.append(cb)

    file_path = Path(__file__).resolve().parent / "base_graphs" / f"NR_{bg}_{ils}.txt"

    circulants = {}

    with open(file_path, "r") as file:
        i_c = 0
        j_c = 0

        for line in file:
            vijs = line.split()

            for vij in vijs:
                vij = int(vij)

                if vij > -1:
                    if i_c not in circulants:
                        circulants[i_c] = []

                    circulants[i_c].append((j_c, vij % zc))

                j_c += 1

            j_c = 0
            i_c += 1

    final_code_blocks = []

    for cb in code_blocks:
        shiftedSystematicBlocks = []
        kb = 22 if bg == 1 else 10

        for i in range(len(circulants)):
            row = circulants.get(i)
            shiftedSystematicBlock = None

            if row is None:
                shiftedSystematicBlocks.append(bitarray([0] * zc))
                continue

            for column, shift in row:
                if column >= kb:
                    continue

                block = cb[column * zc : (column + 1) * zc].copy()
                block.rotate(-shift)

                shiftedSystematicBlock = block if shiftedSystematicBlock is None else shiftedSystematicBlock ^ block

            shiftedSystematicBlocks.append(shiftedSystematicBlock if shiftedSystematicBlock is not None else bitarray([0] * zc))

        p0 = shiftedSystematicBlocks[0].copy()

        for i in range(1, 4):
            p0 ^= shiftedSystematicBlocks[i]

        p0.rotate(next((item[1] for item in circulants[bg] if item[0] == kb), None)) # shift at (bg, kb)

        shiftedp0Forp1 = p0.copy()
        shiftedp0Forp1.rotate(zc - next((item[1] for item in circulants[0] if item[0] == kb), None))
        p1 = shiftedSystematicBlocks[0] ^ shiftedp0Forp1 # shift at (0, kb)

        shiftedp0Forp3 = p0.copy()
        shiftedp0Forp3.rotate(zc - next((item[1] for item in circulants[3] if item[0] == kb), None))
        p3 = shiftedSystematicBlocks[3] ^ shiftedp0Forp3 # shift at (3, kb)

        p2 = None
        
        if bg == 1:
            shiftedp3 = p3.copy()
            shiftedp3.rotate(zc - next((item[1] for item in circulants[2] if item[0] == 25), None))
            p2 = shiftedSystematicBlocks[2] ^ shiftedp3 # shift at (2, 25), 25 is kb + 3 here
        else:
            shiftedp1 = p1.copy()
            shiftedp1.rotate(zc - next((item[1] for item in circulants[1] if item[0] == 11), None))
            p2 = shiftedSystematicBlocks[1] ^ shiftedp1 # shift at (1, 11), 11 is kb + 1 here

        solved = [p0, p1, p2, p3]

        for i in range(4, len(circulants)):
            row = circulants[i]
            pn = shiftedSystematicBlocks[i]

            if len(row) > 1:
                for j in range(0, len(row) - 1): # the unknown is the last element in the row
                    parityCoreBlock = row[j]

                    if (parityCoreBlock[0] >= kb):
                        temp_parity = solved[parityCoreBlock[0] - kb].copy()
                        temp_parity.rotate(-parityCoreBlock[1])
                        pn ^= temp_parity

            solved.append(pn) # we can simply append since the column index of the unknown is just one more than the last solved

        codeword = cb[2* zc:]

        for parityBlock in solved:
            codeword.extend(parityBlock)

        final_code_blocks.append(codeword)

    null_start = k_prime - 2 * zc # the start index of the filler bits
    null_end = k - 2 * zc # the end index of the filler bits
    # the 2 * zc is because of the puncturing (cb[2* zc:])

    return final_code_blocks, null_start, null_end, bg, zc

# no TBoMS and LBRM
def rate_match(ds: list[bitarray], null_start: int, null_end: int, bg: int, zc: int, nl: int, qm: int, g: int, rv: int):
    if g % (nl * qm) != 0:
        print("Invalid g, nl, qm combination.")
        return

    ncb = len(ds[0])
    c_prime = len(ds)
    
    symbol_groups = g // (nl * qm)
    gamma = symbol_groups % c_prime
    temp = g // (nl * qm * c_prime)
    er_floor = nl * qm * temp
    er_ceiling = nl * qm * (temp + 1)

    k0 = 0

    if rv > 0:
        if bg == 1:
            zc_coeff = 66

            if rv == 1:
                ncb_coeff = 17
            elif rv == 2:
                ncb_coeff = 33
            else:
                ncb_coeff = 56
        else:
            zc_coeff = 50

            if rv == 1:
                ncb_coeff = 13
            elif rv == 2:
                ncb_coeff = 25
            else:
                ncb_coeff = 43

        k0 = ((ncb_coeff * ncb) // (zc_coeff * zc)) * zc

    final = bitarray()

    for i in range(0, len(ds)):
        d = ds[i]
        er = er_floor if i < c_prime - gamma else er_ceiling
        j = 0
        k = 0
        e = bitarray()

        while (k < er):
            idx = (k0 + j) % ncb

            if idx >= null_start and idx < null_end:
                j += 1
                continue

            e.append(d[idx])

            j += 1
            k += 1

        f = bitarray()

        if (qm > 1):
            for j in range(er):
                f.append(e[(j % qm * (er // qm) + j // qm)])
        else:
            f = e

        final.extend(f)

    return final

LIFTING_SIZES = create_ls()
bits = bitarray('011010000110100110101010')
print(bits)
ds, null_start, null_end, bg, zc = encode(bits, 0.5)
print(ds)
print(rate_match(ds, null_start, null_end, bg, zc, 1, 4, 80, 0))
