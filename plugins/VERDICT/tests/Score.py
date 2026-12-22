# Scores AnalysisLab output with the confidence the plugin itself computed (the "conf" column).
#   python3 tests/Score.py out1.csv [out2.csv ...]
import csv, sys, math
rows = [r for f in sys.argv[1:] for r in csv.DictReader(open(f))]; finds = [r for r in rows if r['row'] == 'find']
cases = {(r['seed'], r['type']) for r in rows}; plants = {}
for r in rows:
    if r['label'] != '1': continue
    key = (r['seed'], r['type'], r['plantHz']); d = plants.setdefault(key, {'eff': float(r['effect']), 'p': 0.0, 'type': r['type'], 'err': None, 'from': float(r['plantFrom']), 'to': float(r['plantTo']), 'tot': float(r['seconds']), 'sec': None})
    if r['row'] == 'find' and float(r['conf']) > d['p']: d['p'] = float(r['conf']); d['err'] = abs(1200 * math.log2(float(r['freq']) / float(r['plantHz']))); d['sec'] = (float(r['secFrom']), float(r['secTo']))
aud = [p for p in plants.values() if p['eff'] >= 3]; big = [p for p in aud if p['eff'] >= 6]
print(f"{len(cases)} pieces, {len(plants)} planted, {len(aud)} audible (their band at least 3 dB louder), {len(big)} of those clearly so (6 dB)")
names = {'0': 'melody', '1': 'bass', '2': 'full mix', '3': 'drums'}
for thr in (0.5, 0.75, 0.9):
    fa = [r for r in finds if r['label'] == '0' and float(r['conf']) >= thr]
    print(f"  {int(thr*100)} % and above: {sum(p['p'] >= thr for p in aud)} of {len(aud)} audible found ({100*sum(p['p'] >= thr for p in aud)/len(aud):.0f} %), {sum(p['p'] >= thr for p in big)} of {len(big)} clear ones ({100*sum(p['p'] >= thr for p in big)/max(1,len(big)):.0f} %), false finds {len(fa)} ({len(fa)/len(cases):.2f} a piece)")
    print('      ' + '   '.join(f"{names[t]}: {sum(p['p'] >= thr and p['type'] == t for p in aud)}/{sum(p['type'] == t for p in aud)} found, {sum(r['type'] == t for r in fa)} false" for t in '0123'))
print('  is the figure honest?  ' + '   '.join(f"{lo}-{min(hi,100)} %: {sum(r['label'] == '1' for r in g)} of {len(g)} real ({100*sum(r['label'] == '1' for r in g)/max(1,len(g)):.0f} %)" for lo, hi in ((0, 25), (25, 50), (50, 75), (75, 90), (90, 101)) for g in [[r for r in finds if lo <= float(r['conf']) * 100 < hi]]))
errs = sorted(p['err'] for p in aud if p['p'] >= 0.5); print(f"  frequency of the finds: median {errs[len(errs)//2]:.1f} cents off, 90 % within {errs[int(len(errs)*0.9)]:.1f} cents")
part = [p for p in aud if p['to'] - p['from'] < p['tot'] - 1 and p['p'] >= 0.5]
if part: print(f"  resonances planted in one part of the song, found: {len(part)}; start off by a median of {sorted(abs(p['sec'][0]-p['from']) for p in part)[len(part)//2]:.1f} s, end by {sorted(abs(p['sec'][1]-p['to']) for p in part)[len(part)//2]:.1f} s")
clean = [c for c in cases if not any((c[0], c[1]) == (k[0], k[1]) for k in plants)]; cf = sum(1 for c in clean if any(r['seed'] == c[0] and r['type'] == c[1] and float(r['conf']) >= 0.75 for r in finds))
print(f"  pieces with nothing planted: {len(clean)}; of those, given a 75 % find anyway: {cf}")
