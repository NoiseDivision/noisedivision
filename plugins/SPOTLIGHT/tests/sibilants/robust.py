# The same vocals through darker and brighter "microphones": the sibilants are where they were, so the labels of the
# original are the reference. A precise de-esser should find the same ones whatever the tone of the recording.
import numpy as np, soundfile as sf, scipy.signal as sg, scipy.ndimage as nd, subprocess, os, sys
from label import label
R=sys.argv[1] if len(sys.argv)>1 else ''
def shelf(x,sr,f,g):
    A=10**(g/40); w=2*np.pi*f/sr; c=np.cos(w); s=np.sin(w); al=s/2*np.sqrt(2); k=2*np.sqrt(A)*al
    b=[A*((A+1)+(A-1)*c+k), -2*A*((A-1)+(A+1)*c), A*((A+1)+(A-1)*c-k)]; a=[(A+1)-(A-1)*c+k, 2*((A-1)-(A+1)*c), (A+1)-(A-1)*c-k]
    return sg.lfilter(b,a,x,axis=0)
tot=dict(n=0,hit=0,loud=0,loudhit=0); rows=[]
for V in ['/tmp/vsrc/AZIMOTH_VOCAL.flac','/tmp/vsrc/Before_Vocal.wav']:
    x,sr=sf.read(V); x=x if x.ndim>1 else np.stack([x,x],1)
    sib,active,_,hop,hidb,_=label(V); lab,cnt=nd.label(sib); near=nd.binary_dilation(sib,np.ones(11))
    for name,y in (('as recorded',x),('dark mic (-9 dB above 4 kHz)',shelf(x,sr,4000,-9)),('bright mic (+6 dB above 5 kHz)',shelf(x,sr,5000,6)*0.5),('20 dB quieter',x*0.1)):
        sf.write('v.wav',y,sr,subtype='FLOAT')
        subprocess.run([R,'v.wav','o.wav','preset=MODERN POP AIR','amount=100'],env=dict(os.environ,SPOT_DUMP='/tmp/spot_ess/r.bin'),capture_output=True)
        g=np.fromfile('r.bin',dtype=np.float32)[12:][:len(sib)]; m=min(len(g),len(sib))
        sc=np.fromfile('r.bin2',dtype=np.float32)[12:][:len(sib)] if os.path.exists('r.bin2') else g*0; os.path.exists('r.bin2') and os.remove('r.bin2')
        # the loudest half of the sibilants (by their hiss level in the original) are the ones that matter
        lev=[hidb[:m][lab[:m]==i].max() if (lab[:m]==i).any() else -99 for i in range(1,cnt+1)]; med=np.median(lev)
        hit=[g[:m][lab[:m]==i].max()>0.5 if (lab[:m]==i).any() else False for i in range(1,cnt+1)]
        rec=[sc[:m][lab[:m]==i].max()>0.5 if (lab[:m]==i).any() else False for i in range(1,cnt+1)]; recoff=100*(sc[:m][(active&~near)[:m]]>0.5).mean()
        cut=[g[:m][lab[:m]==i].max() if (lab[:m]==i).any() else 0 for i in range(1,cnt+1)]
        loud=[l>=med for l in lev]; off=(active&~near)[:m]
        rows.append((sum(rec),recoff,V.split('/')[-1][:8],name,cnt,sum(hit),sum(loud),sum(h for h,l in zip(hit,loud) if l),np.mean([c for c,l in zip(cut,loud) if l]),np.std([c for c,l in zip(cut,loud) if l]),100*(g[:m][off]>0.5).mean(),np.percentile(g[:m][off],99)))
print(f"{'vocal':9s}{'version':32s} recognised (elsewhere)  cut  loud cut  cut on loud (mean, spread)  on elsewhere  worst elsewhere")
for q in rows:
    r=q[2:]; print(f"{r[0]:9s}{r[1]:32s} {q[0]:2d}/{r[2]:2d}  ({q[1]:4.1f} %)        {r[3]:2d}/{r[2]:2d}  {r[5]:2d}/{r[4]:2d}      {r[6]:4.1f} dB  +-{r[7]:3.1f}             {r[8]:4.1f} %        {r[9]:4.1f} dB")
