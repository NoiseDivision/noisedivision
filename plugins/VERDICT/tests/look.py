# A quick look at AnalysisLab's output:  python3 tests/look.py out.csv [how many rows to show]
import csv, sys
rows = list(csv.DictReader(open(sys.argv[1]))); N = int(sys.argv[2]) if len(sys.argv) > 2 else 10
f = [r for r in rows if r['row'] == 'find']; m = [r for r in rows if r['row'] == 'miss']
aud = lambda r: float(r['effect']) >= 3.0
print('finds', len(f), 'true', sum(r['label'] == '1' for r in f), 'false', sum(r['label'] == '0' for r in f), 'missed', len(m), 'of which audible (band 3 dB louder)', sum(aud(r) for r in m))
for t in '0123':
    ff = [r for r in f if r['type'] == t]; print(' type', t, 'true', sum(r['label'] == '1' for r in ff), 'false', sum(r['label'] == '0' for r in ff), 'miss', sum(r['type'] == t for r in m), 'audible miss', sum(r['type'] == t and aud(r) for r in m))
K = ['type', 'freq', 'plantHz', 'effect', 'plantQ', 'prom', 'widthCents', 'jitter', 'contexts', 'overtones', 'loose', 'hitShare', 'amongNotes', 'family', 'presence', 'grid', 'tail', 'secondsSeen', 'drone', 'ostinato']
def show(t, rs):
    print(t)
    for r in rs: print('  ' + ' '.join(f"{k[:4]}={r[k]}" for k in K))
show('audible misses', [r for r in m if aud(r)][:N]); show('false', [x for x in f if x['label'] == '0'][:N]); show('true', [x for x in f if x['label'] == '1'][:N])
