# Results by frequency range, with the sliding line the plugin uses (looser above 4 kHz, stricter below 1 kHz).
#   python3 tests/Bands.py out1.csv [...]
import csv, sys
rows = [r for f in sys.argv[1:] for r in csv.DictReader(open(f))]; finds = [r for r in rows if r['row'] == 'find']; cases = len({(r['seed'], r['type'], r['seconds']) for r in rows})
def line(hz, user): return max(0.30, min(0.97, user + (-0.15 if hz >= 4000 else 0.0 if hz >= 1000 else 0.07 if hz >= 200 else 0.12)))
plants = {}
for r in rows:
    if r['label'] == '1' and float(r['effect']) >= 3: k = (r['seed'], r['type'], r['seconds'], r['plantHz']); plants[k] = max(plants.get(k, 0.0), float(r['conf']) if r['row'] == 'find' else 0.0)
print(cases, 'pieces; the user line at 75 % (so: 60 % above 4 kHz, 75 % from 1 to 4 kHz, 82 % from 200 Hz, 87 % below)')
tf = tp = tn = 0
for lo, hi, name in ((40, 200, 'below 200 Hz'), (200, 1000, '200 Hz - 1 kHz'), (1000, 4000, '1 - 4 kHz'), (4000, 13000, '4 - 12 kHz')):
    p = [(float(k[3]), v) for k, v in plants.items() if lo <= float(k[3]) < hi]; fa = [r for r in finds if r['label'] == '0' and lo <= float(r['freq']) < hi]
    got = sum(v >= line(h, 0.75) for h, v in p); false = sum(float(r['conf']) >= line(float(r['freq']), 0.75) for r in fa); real = sum(1 for r in finds if r['label'] == '1' and lo <= float(r['freq']) < hi and float(r['conf']) >= line(float(r['freq']), 0.75))
    tf += false; tp += got; tn += len(p)
    print(f"  {name:15s} audible plants {len(p):3d}  found {got:3d} ({100*got/max(1,len(p)):.0f} %)  never a candidate {sum(v == 0 for h, v in p):3d}  false finds {false:2d}  of what was cut, real: {100*real/max(1,real+false):.0f} %")
print(f"  all             audible plants {tn:3d}  found {tp:3d} ({100*tp/max(1,tn):.0f} %)  false finds {tf} ({tf/cases:.2f} a piece)")
