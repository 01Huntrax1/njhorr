#!/usr/bin/env python3
"""Cuts single presets out of a SoundFont 2 file into small .sf2 files (pure python, no libraries).
   python3 sf2cut.py <in.sf2> <out_dir> "<bank>:<program>:<name>" ...   (bank 128 = drum kit)"""
import os, struct, sys
def chunks(b, o, end):
    while o + 8 <= end:
        cid = b[o:o + 4]; sz = struct.unpack_from("<I", b, o + 4)[0]
        yield cid, o + 8, sz
        o += 8 + sz + (sz & 1)
class SF:
    def __init__(self, path):
        b = open(path, "rb").read(); self.b = b
        assert b[:4] == b"RIFF" and b[8:12] == b"sfbk"
        self.t = {}; self.smpl = None
        for cid, o, sz in chunks(b, 12, len(b)):
            if cid == b"LIST":
                kind = b[o:o + 4]
                for c2, o2, s2 in chunks(b, o + 4, o + sz):
                    if kind == b"sdta" and c2 == b"smpl": self.smpl = (o2, s2)
                    if kind == b"sdta" and c2 == b"sm24": raise SystemExit("24 bit SoundFont: not supported")
                    if kind == b"pdta": self.t[c2.decode()] = b[o2:o2 + s2]
        def recs(name, fmt):
            sz = struct.calcsize(fmt); d = self.t[name]; return [struct.unpack_from(fmt, d, i * sz) for i in range(len(d) // sz)]
        self.phdr = recs("phdr", "<20sHHHIII"); self.pbag = recs("pbag", "<HH"); self.pmod = recs("pmod", "<10s")
        self.pgen = recs("pgen", "<HH"); self.inst = recs("inst", "<20sH"); self.ibag = recs("ibag", "<HH"); self.imod = recs("imod", "<10s")
        self.igen = recs("igen", "<HH"); self.shdr = recs("shdr", "<20sIIIIIBbHH")
    def cut(self, bank, prog, name):
        pi = next(i for i, p in enumerate(self.phdr[:-1]) if p[2] == bank and p[1] == prog)
        pb = range(self.phdr[pi][3], self.phdr[pi + 1][3])
        new_pbag, new_pgen, new_pmod = [], [], []; inst_map = {}; insts = []
        for bg in pb:
            g0, g1 = self.pbag[bg][0], self.pbag[bg + 1][0]; m0, m1 = self.pbag[bg][1], self.pbag[bg + 1][1]
            new_pbag.append((len(new_pgen), len(new_pmod)))
            for g in range(g0, g1):
                op, am = self.pgen[g]
                if op == 41:
                    if am not in inst_map: inst_map[am] = len(insts); insts.append(am)
                    am = inst_map[am]
                new_pgen.append((op, am))
            new_pmod += self.pmod[m0:m1]
        new_pbag.append((len(new_pgen), len(new_pmod)))
        smp_map = {}; samples = []
        def use(s):
            if s not in smp_map: smp_map[s] = len(samples); samples.append(s)
            return smp_map[s]
        new_inst, new_ibag, new_igen, new_imod = [], [], [], []
        for ii in insts:
            nm = self.inst[ii][0]; new_inst.append((nm, len(new_ibag)))
            for bg in range(self.inst[ii][1], self.inst[ii + 1][1]):
                g0, g1 = self.ibag[bg][0], self.ibag[bg + 1][0]; m0, m1 = self.ibag[bg][1], self.ibag[bg + 1][1]
                new_ibag.append((len(new_igen), len(new_imod)))
                for g in range(g0, g1):
                    op, am = self.igen[g]
                    if op == 53: am = use(am)
                    new_igen.append((op, am))
                new_imod += self.imod[m0:m1]
        new_ibag.append((len(new_igen), len(new_imod)))
        # linked (stereo) samples must come along: their link is remapped
        i = 0
        while i < len(samples):
            s = self.shdr[samples[i]]
            if s[9] in (2, 4, 0x8002, 0x8004): use(s[8])   # right / left sample with a link
            i += 1
        smpl0, _ = self.smpl; data = bytearray(); shdr = []
        for ns, s in enumerate(samples):
            h = self.shdr[s]; start, end = h[1], h[2]; delta = len(data) // 2 - start
            data += self.b[smpl0 + 2 * start:smpl0 + 2 * (end + 46)]
            data += b"\0" * max(0, 2 * (end + 46 - start) - (len(data) - (len(data) // 2 - delta + 0) * 0) if False else 0)
            link = smp_map.get(h[8], 0) if h[9] in (2, 4, 0x8002, 0x8004) else 0
            shdr.append((h[0], start + delta, end + delta, h[3] + delta, h[4] + delta, h[5], h[6], h[7], link, h[9]))
        shdr.append((b"EOS".ljust(20, b"\0"), 0, 0, 0, 0, 0, 0, 0, 0, 0))
        phdr = [(name.encode()[:19].ljust(20, b"\0"), prog, bank, 0, 0, 0, 0), (b"EOP".ljust(20, b"\0"), 0, 255, len(new_pbag) - 1, 0, 0, 0)]
        new_pgen.append((0, 0)); new_igen.append((0, 0))
        new_pmod.append((b"\0" * 10,)); new_imod.append((b"\0" * 10,))
        new_inst.append((b"EOI".ljust(20, b"\0"), len(new_ibag) - 1))
        def pack(fmt, rows): return b"".join(struct.pack(fmt, *r) for r in rows)
        def ck(cid, d): return cid + struct.pack("<I", len(d)) + d + (b"\0" if len(d) & 1 else b"")
        pdta = b"pdta" + ck(b"phdr", pack("<20sHHHIII", phdr)) + ck(b"pbag", pack("<HH", new_pbag)) + ck(b"pmod", pack("<10s", new_pmod)) + ck(b"pgen", pack("<HH", new_pgen)) \
             + ck(b"inst", pack("<20sH", new_inst)) + ck(b"ibag", pack("<HH", new_ibag)) + ck(b"imod", pack("<10s", new_imod)) + ck(b"igen", pack("<HH", new_igen)) + ck(b"shdr", pack("<20sIIIIIBbHH", shdr))
        info = b"INFO" + ck(b"ifil", struct.pack("<HH", 2, 1)) + ck(b"isng", b"EMU8000\0") + ck(b"INAM", name.encode() + b"\0\0"[:1 + (len(name) % 2 == 0)])
        sdta = b"sdta" + ck(b"smpl", bytes(data))
        body = b"sfbk" + ck(b"LIST", info) + ck(b"LIST", sdta) + ck(b"LIST", pdta)
        return b"RIFF" + struct.pack("<I", len(body)) + body, len(samples), len(data)
if __name__ == "__main__":
    sf = SF(sys.argv[1]); os.makedirs(sys.argv[2], exist_ok=True)
    for spec in sys.argv[3:]:
        bank, prog, name = spec.split(":", 2); out, n, sz = sf.cut(int(bank), int(prog), name)
        open(os.path.join(sys.argv[2], name + ".sf2"), "wb").write(out); print("%-22s %3d samples  %7.2f MB" % (name, n, len(out) / 1e6))
