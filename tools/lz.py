"""LZ-pakkaus generoidulle datalle (piirrokset, musiikki, kartat).

Formaatti on LZ4-tyyppinen; purkaja on src/game/lz.c. Jono sekvenssejä:

    token     1 tavu: ylä-nibble L = literaalien määrä, ala-nibble M = osuman pituus - 4
    [L+]      jos L == 15: lisätavuja, kukin lisätään L:ään, kunnes tavu < 255
    literaalit L tavua
    --- jos syöte loppui, valmis ---
    offset    2 tavua little-endian, 1..65535 taaksepäin purettuun dataan
    [M+]      jos M == 15: lisätavuja kuten L:lle; osuman pituus M + 4

Osuma voi mennä päällekkäin itsensä kanssa (offset < pituus = toisto).
Pakkaaja on deterministinen (sama syöte -> samat tavut).
"""

MIN_MATCH = 4
MAX_OFFSET = 65535
CHAIN = 64          # hakuketjun pituus: isompi = parempi pakkaus, hitaampi


def _ext(out, n):
    while n >= 255:
        out.append(255)
        n -= 255
    out.append(n)


def _seq(out, lit, match_len, offset):
    L = len(lit)
    M = match_len - MIN_MATCH if match_len else 0
    out.append((min(L, 15) << 4) | min(M, 15))
    if L >= 15:
        _ext(out, L - 15)
    out += lit
    if match_len:
        out.append(offset & 255)
        out.append(offset >> 8)
        if M >= 15:
            _ext(out, M - 15)


def compress(data):
    """Pakkaa tavut. Palauttaa bytes."""
    data = bytes(data)
    n = len(data)
    out = bytearray()
    heads = {}
    i = lit_start = 0
    while i < n:
        best_len = best_off = 0
        if i + MIN_MATCH <= n:
            key = data[i:i + MIN_MATCH]
            cands = heads.get(key)
            if cands:
                for p in reversed(cands[-CHAIN:]):
                    if i - p > MAX_OFFSET:
                        break
                    ln = MIN_MATCH
                    while i + ln < n and data[p + ln] == data[i + ln]:
                        ln += 1
                    if ln > best_len:
                        best_len, best_off = ln, i - p
            heads.setdefault(key, []).append(i)
        if best_len >= MIN_MATCH:
            _seq(out, data[lit_start:i], best_len, best_off)
            for j in range(i + 1, min(i + best_len, n - MIN_MATCH + 1)):
                heads.setdefault(data[j:j + MIN_MATCH], []).append(j)
            i += best_len
            lit_start = i
        else:
            i += 1
    _seq(out, data[lit_start:], 0, 0)      # viimeinen: pelkät literaalit (voi olla 0)
    return bytes(out)


def decompress(src, size=None):
    """Purkaa (testeille; peli käyttää src/game/lz.c:tä). size = odotettu koko tai None."""
    src = bytes(src)
    out = bytearray()
    i = 0
    while i < len(src):
        t = src[i]
        i += 1
        L = t >> 4
        if L == 15:
            while True:
                b = src[i]
                i += 1
                L += b
                if b != 255:
                    break
        if i + L > len(src):
            raise ValueError("lz: literaalit katkeavat")
        out += src[i:i + L]
        i += L
        if i >= len(src):
            break
        if i + 2 > len(src):
            raise ValueError("lz: offset katkeaa")
        off = src[i] | (src[i + 1] << 8)
        i += 2
        M = t & 15
        if M == 15:
            while True:
                b = src[i]
                i += 1
                M += b
                if b != 255:
                    break
        M += MIN_MATCH
        if off == 0 or off > len(out):
            raise ValueError("lz: virheellinen offset")
        for _ in range(M):
            out.append(out[-off])
    if size is not None and len(out) != size:
        raise ValueError("lz: koko %d, odotettiin %d" % (len(out), size))
    return bytes(out)


def fnv1a(data):
    """32-bittinen FNV-1a: purun tarkistussumma."""
    h = 0x811C9DC5
    for b in bytes(data):
        h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
    return h


def c_bytes(name, data, per_line=20):
    """C-taulukko tavuista: const uint8_t NAME[n] = {...};"""
    lines = ["const uint8_t %s[%d] = {" % (name, max(1, len(data)))]
    for k in range(0, len(data), per_line):
        lines.append("    " + ",".join("0x%02x" % b for b in data[k:k + per_line]) + ",")
    if not data:
        lines.append("    0")
    lines.append("};")
    return "\n".join(lines) + "\n"
