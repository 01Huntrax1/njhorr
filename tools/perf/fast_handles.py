#!/usr/bin/env python3
"""Replaces the generated getEndpointHandleForName (a chain of ~9000 string compares, called once per parameter when the patch loads: ~40 million
compares) by a hash table lookup.  Idempotent.  python3 tools/perf/fast_handles.py <generated .cpp> ...
Second job (marker NJO-COLD): MSVC ran out of heap space ("fatal error C1060") on the optimizer for the three giant generated functions - addEvent (about 74000 lines: every parameter
handler inlined), _genApply and _gen2Apply (decision trees over all generic modulation destinations).  None of them is audio-rate code (parameter events, a modulation update every 32 samples),
so they are compiled without optimization on MSVC (#pragma optimize); all other functions stay optimized."""
import re, sys
COLD = re.compile(r"^( *)(?:static )?void (?:addEvent \(EndpointHandle endpointHandle|_\w+__gen2?Apply \()[^\n]*\n\1\{\n.*?^\1\}\n", re.S | re.M)
PRE = '#if defined (_MSC_VER) && ! defined (__clang__)\n#pragma optimize ("", off)   // NJO-COLD: huge, not audio-rate (C1060 out of heap space in the optimizer)\n#endif\n'
POST = '#if defined (_MSC_VER) && ! defined (__clang__)\n#pragma optimize ("", on)\n#endif\n'
def cold(path):
    s = open(path).read()
    if "NJO-COLD" in s: print(path, "cold functions already marked"); return
    n = [0]
    def wrap(m): n[0] += 1; return PRE + m.group(0) + POST
    s = COLD.sub(wrap, s)
    assert n[0] >= 2, n[0]
    open(path, "w").write(s); print(path, "optimization off for", n[0], "huge functions")
for path in sys.argv[1:]:
    s = open(path).read()
    m = re.search(r"^( *)static constexpr uint32_t getEndpointHandleForName \(std::string_view endpointName\)\n\1\{\n(.*?)\1    return 0;\n\1\}\n", s, re.S | re.M)
    if not m: print(path, "no hash patch needed"); cold(path); continue
    I = m.group(1)
    rows = re.findall(r'if \(endpointName == "([^"]+)"\)\s+return static_cast<uint32_t> \((EndpointHandles::\w+)\);\n', m.group(2))
    assert rows and len(rows) == m.group(2).count("if (endpointName"), (len(rows), m.group(2).count("if (endpointName"))
    body = I + "static uint32_t getEndpointHandleForName (std::string_view endpointName)\n" + I + "{\n" + I + "    static const std::unordered_map<std::string_view, uint32_t> table = {\n" \
         + "".join(I + '        { "%s", static_cast<uint32_t> (%s) },\n' % r for r in rows) \
         + I + "    };\n\n" + I + "    auto it = table.find (endpointName);\n" + I + "    return it != table.end() ? it->second : 0;\n" + I + "}\n"
    s = s[:m.start()] + body + s[m.end():]
    if "#include <unordered_map>" not in s: s = "#include <unordered_map>\n#include <string_view>\n" + s
    open(path, "w").write(s); print(path, "patched", len(rows), "endpoints"); cold(path)
