"""prof.py CORE.so SAMPLES...: the functions test_host's TH_PROF samples fell in (the unstripped core from build)."""
import bisect, collections, subprocess, sys
syms = []
for l in subprocess.run(['nm', '-C', '--defined-only', sys.argv[1]], capture_output=True, text=True).stdout.splitlines():
    if len(l.split(None, 2)) < 3: continue
    a, t, n = l.split(None, 2)
    if t in 'tTwW' and not n.startswith('$'):
        syms.append((int(a, 16) & ~1, n))
syms.sort()
at = [a for a, _ in syms]
end = at[-1] + 4096
for f in sys.argv[2:]:
    c = collections.Counter()
    pcs = [int(x, 16) for x in open(f)]
    for p in pcs:
        c[syms[bisect.bisect(at, p) - 1][1] if at[0] <= p < end else 'other (game code, libc)'] += 1
    print(f'== {f}: {len(pcs)} samples')
    for n, k in c.most_common(14):
        print(f'{100 * k / len(pcs):5.1f}%  {n}')
