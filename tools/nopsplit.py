"""Find code that starts after ret + 0x90 padding at a 16-aligned address inside a detected function."""
import json, struct, sys
from capstone import Cs, CS_ARCH_X86, CS_MODE_32
xbe = open(sys.argv[1], 'rb').read()
fs = json.load(open(sys.argv[2]))
base = struct.unpack_from('<I', xbe, 0x104)[0]
nsec, secha = struct.unpack_from('<II', xbe, 0x11C)
secs = []
for i in range(nsec):
    fl, va, vsz, raw, rsz, na = struct.unpack_from('<6I', xbe, secha - base + i * 56)
    secs.append((va, raw, rsz))
def read(va, n):
    for sva, raw, rsz in secs:
        if sva <= va < sva + rsz:
            return xbe[raw + va - sva: raw + min(va - sva + n, rsz)]
    return b''
md = Cs(CS_ARCH_X86, CS_MODE_32)
out = []
for f in fs:
    s, e = int(f['start'], 16), int(f['end'], 16)
    if s >= 0x21BEE0: continue
    ins = list(md.disasm(read(s, e - s), s))
    for k, x in enumerate(ins):
        if x.mnemonic != 'ret': continue
        j = k + 1; n = 0
        while j < len(ins) and ins[j].mnemonic == 'nop' and ins[j].size == 1:
            j += 1; n += 1
        if j < len(ins) and n >= 1 and ins[j].address % 16 == 0 and ins[j].address < e:
            out.append((ins[j].address, s, ins[j].mnemonic + ' ' + ins[j].op_str))
for a, s, t in out: print('%08X in %08X  %s' % (a, s, t))
print(len(out), file=sys.stderr)
json.dump(['0x%08X' % a for a, s, t in out], open(sys.argv[3], 'w'))
