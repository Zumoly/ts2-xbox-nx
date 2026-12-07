"""Post-lift: make each unresolved-call stub log its first call ([STUB] 0x...),
so a live missed function shows in the log instead of silently doing nothing.
python tools/stub_log.py out/work/gen/recomp_stubs_unresolved.c"""
import re, sys
p = sys.argv[1]
s = open(p, encoding='utf-8', newline='').read()
if 'clx_stub_hit' in s:
    sys.exit(0)
NL = chr(92) + 'n'
helper = ('#include <stdio.h>\n'
          'static void clx_stub_hit(unsigned va, int *once)\n'
          '{\n    if (*once) return;\n    *once = 1;\n'
          '    fprintf(stderr, "[STUB] unresolved call target 0x%08X reached (esp %08X)' + NL + '", va, (unsigned)g_esp);\n}\n\n')
def rep(m):
    return ('void sub_%s(void) { static int once; clx_stub_hit(0x%su, &once); g_esp += %s;'
            % (m.group(1), m.group(1), m.group(2)))
s, n = re.subn(r'void sub_([0-9A-F]{8})\(void\) \{ g_esp \+= (\d+);', rep, s)
i = s.index('#include "recomp_funcs.h"') + len('#include "recomp_funcs.h"\n')
s = s[:i] + helper + s[i:]
open(p, 'w', encoding='utf-8', newline='').write(s)
print('stub_log:', n, 'stubs')
