"""Regenerate the checked-in fuzz seed corpora. Run from anywhere."""
from pathlib import Path
import struct


def write_pokomesh_seed() -> None:
    seed = bytearray(b"PMES")
    seed += struct.pack("<IIII", 1, 3, 3, 24)
    for vertex in (
        (-0.5, -0.5, 0.0, 0.0, 0.0, 1.0),
        (0.5, -0.5, 0.0, 0.0, 0.0, 1.0),
        (0.0, 0.5, 0.0, 0.0, 0.0, 1.0),
    ):
        seed += struct.pack("<6f", *vertex)
    seed += struct.pack("<III", 0, 1, 2)
    assert len(seed) == 104
    out = Path(__file__).resolve().parent / "pokomesh" / "seed.pmes"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(bytes(seed))


if __name__ == "__main__":
    write_pokomesh_seed()
