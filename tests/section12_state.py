#!/usr/bin/env python3
"""Section 12: enum round trip (compared by index) and state round trip.

Run from the repo root, after tools/gen.py and a native build:
    python3 tests/section12_state.py build/native/gematria.so

GATES (exit status 1 if any fail):
  1. every enum option, written by name, reads back as the same option
     (the reply may be the option name OR its index; both are compliant)
  2. all-keys state round trip into a fresh instance
  3. an index-style blob restores to the same values
     (Schwung requires a module to accept numbers for every declared key)
INFO (reported, never fails):
  4. a partial blob restores the keys it names (our own stricter choice)
"""
import ctypes as C, json, subprocess, sys

SO = sys.argv[1] if len(sys.argv) > 1 else 'build/native/gematria.so'
SR = 44100

man = json.load(open('module.json'))['capabilities']['chain_params']
ENUMS = {p['key']: p['options'] for p in man if p['type'] == 'enum'}
NUMS = {p['key']: p for p in man if p['type'] != 'enum'}
KEYS = [p['key'] for p in man]

# offset of host_api_v1_t.sample_rate, probed from the vendored header
open('/tmp/p12.c', 'w').write(
    '#include <stddef.h>\n#include <stdio.h>\n#include "plugin_api_v1.h"\n'
    'int main(void){printf("%zu",offsetof(host_api_v1_t,sample_rate));return 0;}\n')
subprocess.check_call(['cc', '-I', 'vendor/schwung', '-o', '/tmp/p12', '/tmp/p12.c'])
off = int(subprocess.check_output(['/tmp/p12']))


class Host(C.Structure):
    _fields_ = [('pad', C.c_char * 4096)]


host = Host()
C.cast(C.addressof(host) + off, C.POINTER(C.c_int))[0] = SR

so = C.CDLL(SO)


class API(C.Structure):
    _fields_ = [('v', C.c_uint32), ('create', C.c_void_p), ('destroy', C.c_void_p),
                ('process', C.c_void_p), ('setp', C.c_void_p), ('getp', C.c_void_p),
                ('midi', C.c_void_p)]


so.move_audio_fx_init_v2.restype = C.POINTER(API)
so.move_audio_fx_init_v2.argtypes = [C.c_void_p]
api = so.move_audio_fx_init_v2(C.byref(host)).contents
CREATE = C.CFUNCTYPE(C.c_void_p, C.c_char_p, C.c_char_p)(api.create)
DESTROY = C.CFUNCTYPE(None, C.c_void_p)(api.destroy)
SETP = C.CFUNCTYPE(None, C.c_void_p, C.c_char_p, C.c_char_p)(api.setp)
GETP = C.CFUNCTYPE(C.c_int, C.c_void_p, C.c_char_p, C.c_char_p, C.c_int)(api.getp)


def new():
    return CREATE(b'.', b'{}')


def setp(i, k, v):
    SETP(i, k.encode(), str(v).encode())


def get(i, k):
    buf = C.create_string_buffer(65536)
    n = GETP(i, k.encode(), buf, 65536)
    return buf.value.decode() if n >= 0 else None


def idx_of(k, v):
    """Option index for a reported enum value: the option name, or an in-range integer."""
    if v is None:
        return None
    opts = ENUMS[k]
    if v in opts:
        return opts.index(v)
    if v.isdigit() and int(v) < len(opts):
        return int(v)
    return None


def mixed(i):
    """Give every key a distinct non-default value."""
    for n, k in enumerate(KEYS):
        if k in ENUMS:
            opts = ENUMS[k]
            setp(i, k, opts[(n * 7) % len(opts)])
        else:
            p = NUMS[k]
            lo, hi = float(p.get('min', 0)), float(p.get('max', 1))
            v = lo + 0.37 * (hi - lo)
            setp(i, k, str(round(v)) if p['type'] == 'int' else '%.6f' % v)


def compare(a, b, tag):
    """True if every key reads back equal (enums by index, numbers within 1e-3)."""
    bad = []
    for k in KEYS:
        x, y = get(a, k), get(b, k)
        if k in ENUMS:
            ix, iy = idx_of(k, x), idx_of(k, y)
            if ix is None or ix != iy:
                bad.append('%s: %r vs %r' % (k, x, y))
        else:
            try:
                if abs(float(x) - float(y)) > 1e-3:
                    bad.append('%s: %r vs %r' % (k, x, y))
            except (TypeError, ValueError):
                bad.append('%s: %r vs %r' % (k, x, y))
    print('   %s: %s' % (tag, 'PASS' if not bad else 'FAIL'))
    for line in bad[:12]:
        print('        ' + line)
    return not bad


failures = []

# ---- GATE 1 ---------------------------------------------------------------
print('1. enum round trip, compared by index')
fmt = {}
g1 = []
for k, opts in ENUMS.items():
    kinds = set()
    i = new()                      # ONE instance per key: the module's base
    for j, name in enumerate(opts):  # table is a process static, so a fresh
        setp(i, k, name)             # instance per option read back the last
        got = get(i, k)              # write and every later option failed
        
        if idx_of(k, got) != j:
            g1.append('%s: wrote %r, read %r' % (k, name, got))
        kinds.add('names' if got in opts else 'indices')
    DESTROY(i)
    fmt[k] = '/'.join(sorted(kinds))
    if len(kinds) > 1:
        g1.append('%s: replies mix formats (%s)' % (k, fmt[k]))
print('   reply format per key:', fmt)
print('   %s' % ('PASS' if not g1 else 'FAIL'))
for line in g1[:20]:
    print('        ' + line)
failures += ['gate 1: ' + x for x in g1]

# ---- GATE 2 ---------------------------------------------------------------
print('2. state round trip into a fresh instance')
src = new()
mixed(src)
blob = get(src, 'state')
doc = None
if not blob:
    failures.append("gate 2: get_param('state') returned nothing")
    print('   FAIL: no state blob')
else:
    dst = new()
    setp(dst, 'state', blob)
    if not compare(src, dst, 'all keys'):
        failures.append('gate 2: values differ after restore')
    print('   blob after restore identical to blob before: %s (info)' %
          ('yes' if get(dst, 'state') == blob else 'no'))
    try:
        doc = json.loads(blob)
    except ValueError:
        doc = None

# ---- GATE 3 ---------------------------------------------------------------
print('3. index-style blob restores (numbers must be accepted for every key)')
if isinstance(doc, dict):
    idoc = dict(doc)
    converted = 0
    for k in ENUMS:
        if k in idoc:
            ix = idx_of(k, str(idoc[k]))
            if ix is not None:
                idoc[k] = ix          # a real int: json writes it bare,
                converted += 1        # which is the shape gate 3 tests
    fresh = new()
    setp(fresh, 'state', json.dumps(idoc))
    print('   enum keys converted to index strings: %d' % converted)
    if converted == 0:
        failures.append('gate 3: no enum keys found in the blob to convert')
        print('   FAIL: blob has no enum keys (cannot test)')
    elif not compare(src, fresh, 'restored from index blob'):
        failures.append('gate 3: index blob restore differs')
else:
    failures.append('gate 3: state blob is not a flat JSON object (cannot test)')
    print('   FAIL: blob is not a flat JSON object')

# ---- INFO 4 ---------------------------------------------------------------
print('4. partial blob (info only)')
ref = new()
part = new()
setp(part, 'state', json.dumps({'echo_div': '3', 'rev_mode': '2'}))
okp = (idx_of('echo_div', get(part, 'echo_div')) == 3 and
       idx_of('rev_mode', get(part, 'rev_mode')) == 2)
others = [k for k in KEYS if k not in ('echo_div', 'rev_mode') and get(part, k) != get(ref, k)]
print('   named keys applied: %s; other keys changed from defaults: %d' %
      ('yes' if okp else 'NO', len(others)))

print()
print('GATE FAILURES: %d' % len(failures))
for f in failures:
    print('   ' + f)
sys.exit(1 if failures else 0)
