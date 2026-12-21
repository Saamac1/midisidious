"""
midisidious: MDS_FAST_MATH (taulukot) vs. MDS_FAST_MATH=0 (libm). Sama tapaus kummallakin
käännöksellä, ääni saa poiketa vain kuulumattomasti. Binäärit: make test (build/fastmath_ref*).
"""
import array
import math
import os
import subprocess
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FAST = os.path.join(ROOT, "build", "fastmath_ref")
EXACT = os.path.join(ROOT, "build", "fastmath_ref_exact")
# Alku (0,25 s) täsmää tiukasti: kaavavirhe näkyy heti. Koko näytteessä sallitaan kertyvä
# vaihe-ero: sävelkorkeudet eroavat noin 1e-7 (0,0002 senttiä), mikä saha-aallon reunoissa
# laskee SNR:n noin 70 dB:iin 1,5 sekunnissa (glide, scoop). Kuuluva virhe (1 sentti) putoaisi lähelle 0 dB:ä.
MIN_SNR_START_DB = 80.0
MIN_SNR_DB = 65.0
START = 44100 // 4 * 2


def snr_db(a, b):
    sig = sum(x * x for x in b)
    err = sum((x - y) ** 2 for x, y in zip(a, b))
    return (10 * math.log10(sig / err) if err > 0 else math.inf), sig


def render(binary, case):
    out = subprocess.run([binary, str(case)], check=True, capture_output=True).stdout
    a = array.array("f")
    a.frombytes(out)
    return a


@unittest.skipUnless(os.path.exists(FAST) and os.path.exists(EXACT), "aja make test (fastmath_ref puuttuu)")
class FastMathTest(unittest.TestCase):
    def test_snr(self):
        names = subprocess.run([FAST], check=True, capture_output=True, text=True).stdout.split()
        self.assertGreater(len(names), 0)
        for i, name in enumerate(names):
            with self.subTest(tapaus=name):
                a, b = render(FAST, i), render(EXACT, i)
                self.assertEqual(len(a), len(b))
                snr, sig = snr_db(a, b)
                self.assertGreater(sig, 0.0, "hiljaista: tapaus ei soi")
                self.assertGreater(snr, MIN_SNR_DB, f"{name}: SNR {snr:.1f} dB")
                start, _ = snr_db(a[:START], b[:START])
                self.assertGreater(start, MIN_SNR_START_DB, f"{name}: alun SNR {start:.1f} dB")


if __name__ == "__main__":
    unittest.main()
