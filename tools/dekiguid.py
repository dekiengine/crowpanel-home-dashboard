def det_guid(seed: str) -> str:
    off, prime, mask = 14695981039346656037, 1099511628211, (1 << 64) - 1
    h1 = h2 = off
    for i, b in enumerate(seed.encode('utf-8')):
        if i % 2 == 0:
            h1 = ((h1 ^ b) * prime) & mask
        else:
            h2 = ((h2 ^ b) * prime) & mask
    return '%08x-%04x-%04x-%04x-%08x%04x' % (h1 >> 32, (h1 >> 16) & 0xFFFF, h1 & 0xFFFF,
                                           (h2 >> 48) & 0xFFFF, (h2 >> 16) & 0xFFFFFFFF, h2 & 0xFFFF)
