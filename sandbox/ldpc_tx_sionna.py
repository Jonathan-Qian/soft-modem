import torch
from sionna.phy.nr import TBEncoder

bitstring = "011010000110100110101010"  # 24 info bits (minimum valid 3GPP TBS)
u = torch.tensor([[float(b) for b in bitstring]], dtype=torch.float32)

G = 80  # 20 16-QAM symbols -> effective rate = 40 / 80 = 0.5
tb_encoder = TBEncoder(
    target_tb_size=24,
    num_coded_bits=G,
    target_coderate=0.5,
    num_bits_per_symbol=4,
    num_layers=1,
    rv=0,
    use_scrambler=False  # Disables 5G scrambling to match your rate_match() output
)

c_sionna = tb_encoder(u)[0]
print("Sionna TBEncoder (unscrambled):", "".join(str(int(b)) for b in c_sionna.tolist()))
