"""Rebuild an IC-705 DAT after changing bytes of the main CPU image, keeping BI1BIF's LZSS
stream byte-identical outside small re-encoded windows around each change.
A window starts at a flag-group boundary at/before the change and ends at the first original
group boundary >= change_end + 4096 (so no original token after it can read a changed byte),
re-encoded with an optimal parse whose token count is a multiple of 8 (groups stay aligned)."""
import sys, struct, hashlib
sys.path.insert(0, '/home/claude/dl/IC-705-Firmware')
from tools.decode_705_main import decode_main, checked_group_a, decode_a_range, BOOT_SIZE, lzss

def groups(S, osz):
    """[(stream_pos, out_pos)] of every flag group + end."""
    g = []; pos = out = 0
    while out < osz:
        g.append((pos, out)); flags = S[pos]; pos += 1
        for bit in range(8):
            if out >= osz: break
            if flags >> bit & 1: pos += 1; out += 1
            else: out += (S[pos+1] & 15) + 3; pos += 2
    return g, (pos, out)

def encode(N, a, b, aligned):
    N = bytes(N)
    """Optimal LZSS tokens for N[a:b] with history; if aligned, token count % 8 == 0."""
    INF = 1 << 60
    n = b - a
    maxlen = [0]*n; dist = [0]*n
    last = {}
    for q in range(max(0, a-4096), a):
        last.setdefault(N[q:q+3], []).append(q)
    for i in range(n):
        p = a + i; key = N[p:p+3]
        best = 0; bd = 0
        if b - p >= 3:
            for q in reversed(last.get(key, [])[-96:]):
                d = p - q
                if d > 4096: break
                k = 0; lim = min(18, b - p)
                while k < lim and N[q+k] == N[p+k]: k += 1
                if k > best: best, bd = k, d
                if best == 18: break
        maxlen[i] = best if best >= 3 else 0; dist[i] = bd
        last.setdefault(key, []).append(p)
    R = 8 if aligned else 1
    cost = [[INF]*R for _ in range(n+1)]; how = [[None]*R for _ in range(n+1)]
    cost[n][0] = 0
    if not aligned: cost[n] = [0]
    for i in range(n-1, -1, -1):
        for r in range(R):
            nr = (r+1) % R
            best = cost[i+1][nr] + 9; h = 1
            for L in range(3, maxlen[i]+1):
                c = cost[i+L][nr] + 17
                if c < best: best, h = c, L
            cost[i][r] = best; how[i][r] = h
    toks = []; i = 0; r = 0
    assert cost[0][0] < INF
    while i < n:
        h = how[i][r]; p = a + i
        if h == 1: toks.append((1, N[p]))
        else: toks.append((h, (0xFEE + p - dist[i]) & 0xFFF))
        i += h; r = (r+1) % R
    out = bytearray()
    for k in range(0, len(toks), 8):
        grp = toks[k:k+8]; flags = 0; body = bytearray()
        for bit, (h, v) in enumerate(grp):
            if h == 1: flags |= 1 << bit; body.append(v)
            else: body += bytes([v & 0xFF, ((v >> 4) & 0xF0) | (h - 3)])
        out.append(flags); out += body
    return bytes(out)

FT_ART = 0x218500          # first BI1BIF asset after the stream (ab_key_art.h)
GUARD = 0x100

def rebuild(src, new_main):
    b, main, _ = decode_main(src); _, g = checked_group_a(src)
    begin, stop = g['offset'], g['end_exclusive']; st = begin + BOOT_SIZE
    flash = bytes(b) + bytes(decode_a_range(src, st, stop-st, b[-1]))
    csz, osz = struct.unpack_from('<II', flash, BOOT_SIZE)
    assert osz == len(main) == len(new_main)
    S = flash[BOOT_SIZE+8:BOOT_SIZE+8+csz]
    diff = [i for i in range(osz) if main[i] != new_main[i]]
    # change ranges -> windows
    G, end = groups(S, osz); outs = [o for _, o in G]
    import bisect
    clusters = []
    for i in diff:
        if clusters and i < clusters[-1][1] + 4096: clusters[-1][1] = i
        else: clusters.append([i, i])
    wins = []
    for lo, hi in clusters:
        k0 = bisect.bisect_right(outs, lo) - 1
        k1 = bisect.bisect_left(outs, hi + 1 + 4096)
        k1 = k1 if k1 < len(G) else None
        if wins and (wins[-1][1] is None or k0 < wins[-1][1]): wins[-1] = (wins[-1][0], k1)
        else: wins.append((k0, k1))
    new = bytearray(); sp = 0
    for k0, k1 in wins:
        s0, o0 = G[k0]
        if k1 is None: s1, o1 = end; aligned = False
        else: s1, o1 = G[k1]; aligned = True
        new += S[sp:s0]
        seg = encode(new_main, o0, o1, aligned)
        print('  window out 0x%X..0x%X: %d -> %d bytes' % (o0, o1, s1 - s0, len(seg)))
        new += seg; sp = s1
    new += S[sp:end[0]]                     # drop old FF padding after the last token
    limit = FT_ART - GUARD - (BOOT_SIZE + 8)
    print('  stream 0x%X -> 0x%X (BI1BIF limit 0x%X)' % (csz, len(new), limit))
    assert len(new) <= limit, 'does not fit'
    o, used = lzss(bytes(new), osz); assert bytes(o) == bytes(new_main) and used == len(new)
    staged = bytearray(flash)
    # The header always carries the exact stream length (no FF bytes inside the
    # stream): growing uses the unreferenced gap before FT_ART, shrinking leaves
    # erased-flash FF after the stream. A build with 8 FF bytes inside the stream
    # (FD6) was not accepted as a valid slot by the radio.
    span = max(csz, len(new))
    struct.pack_into('<I', staged, BOOT_SIZE, len(new))
    old_end = BOOT_SIZE + 8 + span
    staged[BOOT_SIZE+8:old_end] = bytes(new) + b'\xff' * (span - len(new))
    cand = bytearray(src)
    for i in range(BOOT_SIZE, old_end + 1):
        cand[begin+i] = staged[i] ^ ((staged[i-1] + begin + i - 0x19) & 255)
    cand[stop:stop+16] = hashlib.md5(cand[begin:stop]).digest()
    out = bytes(cand)
    b2, m2, _ = decode_main(out); _, g2 = checked_group_a(out); assert g2['match']
    f2 = bytes(b2) + bytes(decode_a_range(out, st, stop-st, b2[-1]))
    assert m2 == bytes(new_main) and f2[:BOOT_SIZE] == flash[:BOOT_SIZE] and f2[old_end:] == flash[old_end:]
    assert f2[FT_ART:] == flash[FT_ART:]
    assert out[:begin] == src[:begin] and out[stop+16:] == src[stop+16:] and len(out) == len(src)
    return out
