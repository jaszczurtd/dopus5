#!/usr/bin/env python3
"""memcheck-report.py <memcheck log> <process maps> [DOpus source dir]: summary
of a memcheck run (Valgrind started with --fullpath-after=).

Frames Valgrind could not resolve ("0xADDR: ??? (in <file>)", for example
in objects linked with an AxRT linker script it rejects) are resolved with
the process maps taken during the run and addr2line. The log with resolved
frames goes to <memcheck log>.sym.

Errors are grouped by the frame that decides where they belong: the first
frame outside libc and Valgrind's replacements, for a leak the first frame
past the allocation functions. A group is marked DOpus when that frame is in
a source file under the DOpus source directory (or, unresolved, in
DirectoryOpus, dopus5.library or a module), otherwise runtime. Exit status 0 when Valgrind's error summary
counts no errors (suppressed ones excepted; definite leaks count as errors).
"""
import os
import re
import subprocess
import sys

DOPUS = ('(DirectoryOpus)', '(dopus5.library)', '.module)')


def load_maps(path):
    base = {}
    try:
        lines = open(path).read().splitlines()
    except OSError:
        return base
    for line in lines:
        p = line.split(None, 5)
        if len(p) < 6 or not p[5].startswith('/'):
            continue
        a = int(p[0].split('-')[0], 16)
        off = int(p[2], 16)
        base[p[5]] = min(base.get(p[5], a - off), a - off)
    return base


def symbolizer(base):
    cache = {}

    def resolve(addr, path):
        if path not in base or not os.path.exists(path):
            return None
        key = (path, addr - base[path])
        if key not in cache:
            out = subprocess.run(['addr2line', '-f', '-i', '-C', '-e', path, hex(key[1])],
                                 capture_output=True, text=True).stdout.split('\n')
            ok = len(out) > 1 and out[0] and out[0] != '??'
            cache[key] = '%s %s' % (out[0], out[1].split('/source/')[-1].split('/AROS/')[-1]) if ok else None
        return cache[key]
    return resolve


def main():
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    log, maps = sys.argv[1], sys.argv[2]
    source = os.path.realpath(sys.argv[3]) + '/' if len(sys.argv) == 4 else None
    try:
        text = open(log, errors='replace').read().splitlines()
    except OSError as e:
        print('memcheck-report: %s' % e)
        return 1
    resolve = symbolizer(load_maps(maps))
    frame = re.compile(r'(0x[0-9A-F]+): \?\?\? \(in (.+)\)')
    sym = []
    for line in text:
        m = frame.search(line)
        if m:
            s = resolve(int(m.group(1), 16), m.group(2))
            if s:
                line = line[:m.start()] + '%s: %s (%s)' % (m.group(1), s, os.path.basename(m.group(2))) + line[m.end():]
        sym.append(line)
    with open(log + '.sym', 'w') as f:
        f.write('\n'.join(sym) + '\n')

    # error records: a header line, then frames, until an empty "==pid==" line
    records, cur = [], None
    body = re.compile(r'==\d+== (.*)$')
    skip = ('HEAP SUMMARY', 'LEAK SUMMARY', 'ERROR SUMMARY', 'Memcheck,', 'Copyright', 'Using Valgrind',
            'Command:', 'Parent PID', 'For lists', 'For counts', 'Rerun with', 'To see them', 'All heap blocks',
            'in use at exit', 'total heap usage', 'Warning:', 'WARNING:', 'Reachable blocks', 'Use --track-origins',
            'definitely lost:', 'indirectly lost:', 'possibly lost:', 'still reachable:', 'suppressed:')
    for line in sym:
        m = body.match(line)
        if not m:
            continue
        s = m.group(1)
        if not s.strip():
            cur = None
            continue
        if cur is None:
            if s.startswith(' ') or s.strip().startswith(skip) or re.match(r'Thread \d+:$', s):
                continue
            cur = {'kind': s, 'frames': [], 'origin': []}
            records.append(cur)
        else:
            f = re.match(r'\s+(at|by) 0x[0-9A-F]+: (.*)$', s)
            if f:
                (cur['origin'] if cur.get('in_origin') else cur['frames']).append(f.group(2).strip())
            elif 'was created by' in s:
                cur['in_origin'] = True
                cur['origin_kind'] = s.strip()
            elif s.strip() and not cur.get('in_origin'):
                cur['frames'].append('-- ' + s.strip())

    # The frame that decides: past the allocator for a leak, past libc and
    # Valgrind's replacements for other errors
    # allocation functions, and constructors whose result the caller frees
    # (AllocDosObject(), CreateMsgPort(), ...): a leak belongs to their caller
    alloc = re.compile(r'^(malloc|calloc|realloc|memalign|posix_memalign|nommu_AllocMem|'
                       r'(__inline_)?(Exec|Dos)_(\d+_)?(Alloc\w*|CreateMsgPort|CreateIORequest|CreatePool)|'
                       r'AllocVec\w*|AllocMem\w*|AllocPooled\w*|L_AllocMemH\w*)\b')
    # glibc functions called by the code that matters (their frames carry
    # glibc source paths, or the object when glibc has no debug information)
    passthrough = re.compile(r'vgpreload_|libc\.so|/libc\.so|ld-linux|\((stdlib|string|stdio-common|libio|misc|'
                             r'sysdeps|csu|nptl)/|^(____?)?(strtol|atoi|memcpy|memmove|memset|strlen|strcmp)\w*')

    def decisive(r):
        frames = [f for f in r['frames'] if not f.startswith('-- ')]
        leak = 'are definitely lost' in r['kind']
        for f in frames:
            if leak and alloc.match(f):
                continue
            if passthrough.search(f):
                continue
            return f
        return frames[0] if frames else '?'

    def ours(fr):
        return any(d in fr for d in DOPUS) or bool(source and source in fr)
    groups = {}
    for r in records:
        where = decisive(r)
        kind = re.sub(r'0x[0-9A-F]+', 'X', r['kind'])
        kind = re.sub(r'[\d,]+ bytes in [\d,]+ blocks', 'N bytes', kind)
        kind = re.sub(r'loss record [\d,]+ of [\d,]+', 'loss record', kind)
        key = ('DOpus' if ours(where) else 'runtime', kind, where)
        g = groups.setdefault(key, {'n': 0, 'example': r})
        g['n'] += 1

    summary = [s for s in sym if 'ERROR SUMMARY:' in s]
    leaks = [s.split('== ', 1)[-1].strip() for s in sym if re.search(r'== +(definitely|indirectly|possibly) lost:', s)]
    print('memcheck: %s' % (summary[-1].split('== ', 1)[-1] if summary else 'no error summary (Valgrind did not finish)'))
    for s in leaks:
        print('  ' + s)
    nd = sum(g['n'] for k, g in groups.items() if k[0] == 'DOpus')
    nr = sum(g['n'] for k, g in groups.items() if k[0] == 'runtime')
    print('error contexts in DOpus code: %d, in the runtime: %d' % (nd, nr))
    for title in ('DOpus', 'runtime'):
        for key, g in sorted(((k, g) for k, g in groups.items() if k[0] == title), key=lambda kg: -kg[1]['n']):
            r = g['example']
            print('[%s] %dx %s\n      at %s' % (title, g['n'], key[1], key[2]))
            for f in r['frames'][:14]:
                print('        ' + f)
            if r['origin']:
                print('      %s' % r.get('origin_kind', 'origin'))
                for f in r['origin'][:6]:
                    print('        ' + f)
    if not summary:
        return 1
    m = re.search(r'ERROR SUMMARY: (\d+) errors', summary[-1])
    return 0 if m and m.group(1) == '0' else 1


if __name__ == '__main__':
    sys.exit(main())
