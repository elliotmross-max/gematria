#!/usr/bin/env python3
"""usage: edit.py FILE OLD_FILE NEW_FILE -- exactly-one-match replace, or abort."""
import sys
f, o, n = sys.argv[1:4]
s, old, new = open(f).read(), open(o).read(), open(n).read()
assert s.count(old) == 1, f"expected 1 match of OLD, found {s.count(old)}"
s = s.replace(old, new)
assert s.count(old) == 0, "OLD text survives the edit"
assert s.count('{') == s.count('}'), "brace imbalance"
open(f, 'w').write(s)
print("edit ok")
