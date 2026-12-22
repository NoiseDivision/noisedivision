# Fits VERDICT's confidence formula on AnalysisLab output and checks it on material it has not seen.
#   python3 tests/Fit.py train1.csv train2.csv -- test1.csv test2.csv
# Two formulas: one for finds that come from notes' overtones, one for peaks that belong to no note.
import csv, sys, math
import numpy as np
from sklearn.linear_model import LogisticRegression
args = sys.argv[1:]; k = args.index('--'); load = lambda fs: [r for f in fs for r in csv.DictReader(open(f))]
train, test = load(args[:k]), load(args[k + 1:])
F = lambda r, n: float(r[n])
def kind_of(r): return '2' if r['high'] == '1' else r['loose']
def feats(r):
    if r['high'] == '1':
        return [min(20, F(r, 'prom')), math.log(max(1, F(r, 'widthCents')) / 25), F(r, 'hitShare'), math.log(max(1, F(r, 'secondsSeen')) / 10), min(12, F(r, 'levelSpread')) / 5, min(6, F(r, 'crowd')), min(3, F(r, 'comb')), min(10, F(r, 'pulse')) / 5]
    if r['loose'] == '0':
        return [min(20, F(r, 'prom')), math.log(max(12.5, F(r, 'widthCents')) / 25), math.log((F(r, 'jitter') + 2) / 8), min(8, F(r, 'contexts')), min(6, F(r, 'overtones')), F(r, 'hitShare'), F(r, 'presence'),
                min(50, F(r, 'grid')) / 50, max(-6, min(18, F(r, 'tail'))) / 10, math.log(max(1, F(r, 'secondsSeen')) / 10), min(3, F(r, 'family')), F(r, 'baseShare'), min(12, F(r, 'levelSpread')) / 5, F(r, 'agreement'), min(15, F(r, 'devSpread')) / 5, min(10, F(r, 'notesHeard')) / 5, F(r, 'agreement') * min(10, F(r, 'notesHeard')) / 5]
    return [min(30, F(r, 'prom')) / 10, F(r, 'amongNotes'), F(r, 'looseShare'), min(12, F(r, 'levelSpread')) / 5, max(-6, min(18, F(r, 'tail'))) / 10, math.log((F(r, 'jitter') + 2) / 8), min(50, F(r, 'grid')) / 50,
            math.log(max(1, F(r, 'secondsSeen')) / 10), F(r, 'presence'), min(3, F(r, 'family')), F(r, 'hitShare')]
names = {'0': ['prom', 'widthLog', 'jitterLog', 'notes', 'overtones', 'hitShare', 'presence', 'offGrid', 'tail', 'secondsLog', 'family', 'baseShare', 'levelSpread', 'agreement', 'devSpread', 'notesHeard', 'agreeXheard'],
         '1': ['prom', 'amongNotes', 'looseShare', 'levelSpread', 'tail', 'jitterLog', 'offGrid', 'secondsLog', 'presence', 'family', 'hitShare']}
models = {}
names['2'] = ['prom', 'widthLog', 'share', 'secondsLog', 'spread', 'crowd', 'comb', 'pulse']
for kind in '012':
    rows = [r for r in train if r['row'] == 'find' and kind_of(r) == kind]; X = np.array([feats(r) for r in rows]); y = np.array([int(r['label']) for r in rows])
    m = LogisticRegression(C=0.5, max_iter=2000).fit(X, y); models[kind] = m
    print({'0': 'notes', '1': 'loose', '2': 'high'}[kind], 'train rows', len(rows), 'true', int(y.sum()))
    print('   { %.3f, { %s } },' % (m.intercept_[0], ', '.join('%.3f' % c for c in m.coef_[0])), ' //', ' '.join(names[kind]))
def score(rows, tag):
    finds = [r for r in rows if r['row'] == 'find']
    for r in finds: r['p'] = float(models[kind_of(r)].predict_proba(np.array([feats(r)]))[0, 1])
    cases = {(r['seed'], r['type']) for r in rows}; plants = {}
    for r in rows:
        if r['label'] == '1': key = (r['seed'], r['type'], r['plantHz']); plants.setdefault(key, {'eff': float(r['effect']), 'p': 0.0, 'type': r['type'], 'err': None}); 
        if r['label'] == '1' and r['row'] == 'find' and r['p'] > plants[key]['p']: plants[key]['p'] = r['p']; plants[key]['err'] = abs(1200 * math.log2(float(r['freq']) / float(r['plantHz'])))
    aud = [p for p in plants.values() if p['eff'] >= 3]
    print(f"{tag}: {len(cases)} pieces, {len(plants)} planted, {len(aud)} of them audible (their band at least 3 dB louder)")
    for thr in (0.5, 0.75, 0.9):
        fa = [r for r in finds if r['label'] == '0' and r['p'] >= thr]
        print(f"   at {int(thr*100)} % and above: finds {sum(p['p'] >= thr for p in aud)} of {len(aud)} audible plants ({100*sum(p['p'] >= thr for p in aud)/len(aud):.0f} %), false finds {len(fa)} ({len(fa)/len(cases):.2f} a piece)", '| by type', ' '.join(f"{t}:{sum(p['p'] >= thr and p['type'] == t for p in aud)}/{sum(p['type'] == t for p in aud)}+{sum(r['type'] == t for r in fa)}f" for t in '0123'))
    print('   is the figure honest?  ' + '  '.join(f"{lo}-{hi} %: {sum(r['label'] == '1' for r in g)}/{len(g)} real ({100*sum(r['label'] == '1' for r in g)/max(1,len(g)):.0f} %)" for lo, hi in ((0, 25), (25, 50), (50, 75), (75, 90), (90, 101)) for g in [[r for r in finds if lo <= r['p'] * 100 < hi]]))
    errs = sorted(p['err'] for p in aud if p['p'] >= 0.5 and p['err'] is not None); print(f"   frequency error of the finds: median {errs[len(errs)//2]:.1f} cents, 90 % within {errs[int(len(errs)*0.9)]:.1f} cents")
score(train, 'material it was fitted on'); score(test, 'material it has not seen')
