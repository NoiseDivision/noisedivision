# One line per preset: what it does to the demo vocal at 50 and 100, and anything that looks out of range.
import numpy as np, soundfile as sf, subprocess, os, re, sys
R='/tmp/spb/SpotRender_artefacts/Release/SpotRender'
names=[l.split('\t') for l in subprocess.run([R],capture_output=True,text=True).stdout.strip().split('\n')]
d,sr=sf.read('v.wav'); t=np.arange(sr*6)/sr; sf.write('sine.wav',np.stack([0.25*np.sin(2*np.pi*220*t)]*2,1).astype(np.float32),sr,subtype='FLOAT')
def run(inp,out,args,stats=False):
    r=subprocess.run([R,inp,out]+args,capture_output=True,text=True,env=dict(os.environ,SPOT_STATS='1') if stats else os.environ); return r.stdout
def med(txt,key):
    m=re.search(key+r"\s+median\s+(-?[\d.]+) dB\s+95th\s+(-?[\d.]+) dB\s+max\s+(-?[\d.]+) dB\s+working\s+(\d+)",txt); return (float(m[1]),float(m[2]),float(m[3]),int(m[4])) if m else (0,0,0,0)
def band(x,lo,hi):
    S=np.abs(np.fft.rfft(x.mean(1)*np.hanning(len(x))))**2; f=np.fft.rfftfreq(len(x),1/sr); return 10*np.log10(S[(f>=lo)&(f<hi)].sum()+1e-20)
dref,_=sf.read('v.wav'); n=len(dref)
print(f"{'preset':27s}{'amt':>4s} {'fast':>5s} {'slow':>5s} {'ess%':>5s} {'reso':>5s} {'THD%':>5s} {'air':>5s} {'pres':>5s} {'low':>5s} {'space':>6s} {'side':>6s}  notes")
for cat,name in names:
    for amt in (50,100):
        st=run('v.wav','o.wav',['preset='+name,'amount=%d'%amt],True); o,_=sf.read('o.wav'); o=o[768:768+n]
        f1=med(st,'fast compressor'); f2=med(st,'slow compressor'); es=med(st,'de-esser'); rs=med(st,'resonances \(sum\)')
        run('sine.wav','s.wav',['preset='+name,'amount=%d'%amt,'match=0','tGate=-100','tTune=-100','tDeess=-100','tWidth=-100','tSpace=-100'])
        y,_=sf.read('s.wav'); y=y[3*sr:5*sr,0]; S=np.abs(np.fft.rfft(y*np.hanning(len(y))))**2; f=np.fft.rfftfreq(len(y),1/sr); b=lambda fc: S[(f>fc-8)&(f<fc+8)].sum(); thd=100*np.sqrt(sum(b(220*k) for k in range(2,40))/b(220))
        run('v.wav','ns.wav',['preset='+name,'amount=%d'%amt,'tSpace=-100','tWidth=-100','match=0']); run('v.wav','ws.wav',['preset='+name,'amount=%d'%amt,'match=0'])
        a,_=sf.read('ns.wav'); w,_=sf.read('ws.wav'); wet=(w-a)[768:768+n]; dryp=a[768:768+n]
        act=np.abs(dref.mean(1))>10**(-40/20); space=10*np.log10((wet[act]**2).mean()/(dryp[act]**2).mean()+1e-12)
        side=10*np.log10((((o[:,0]-o[:,1])/2)**2).mean()/((o.mean(1))**2).mean()+1e-12)
        tot=lambda x: band(x,100,16000); air=(band(o,10000,16000)-tot(o))-(band(dref,10000,16000)-tot(dref)); pres=(band(o,2500,5000)-tot(o))-(band(dref,2500,5000)-tot(dref)); low=(band(o,60,180)-tot(o))-(band(dref,60,180)-tot(dref))
        notes=[]
        if f1[0]+f2[0]>9: notes.append('heavy compression')
        if es[3]>30: notes.append('de-esser busy')
        if thd>8: notes.append('very gritty')
        if space>-12: notes.append('space loud')
        if air>9: notes.append('very bright')
        if not np.isfinite(o).all(): notes.append('NOT FINITE')
        print(f"{name[:26]:27s}{amt:4d} {f1[0]:5.1f} {f2[0]:5.1f} {es[3]:5d} {rs[0]:5.1f} {thd:5.1f} {air:+5.1f} {pres:+5.1f} {low:+5.1f} {space:6.1f} {side:6.1f}  {', '.join(notes)}")
