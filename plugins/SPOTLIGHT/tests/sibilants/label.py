# A slow, careful reference for where the sibilants are: it looks at whole frames with their neighbours (not causal),
# and needs all of: energy in the hiss band, a high spectral centre, a noise-like top, and no pitch.
import numpy as np, soundfile as sf, scipy.signal as sg, scipy.ndimage as nd, sys
def label(path, hop=64):
    x,sr=sf.read(path); x=x.mean(1) if x.ndim>1 else x
    n=1024; f,t,Z=sg.stft(x,sr,nperseg=n,noverlap=n-hop,window='hann',boundary='zeros',padded=True); P=np.abs(Z)**2
    band=lambda lo,hi: P[(f>=lo)&(f<hi)].sum(0)+1e-20
    tot=band(80,16000); hi=band(4500,11000); mid=band(300,3500)
    cen=(P[(f>=80)&(f<16000)]*f[(f>=80)&(f<16000),None]).sum(0)/tot
    top=P[(f>=3500)&(f<12000)]+1e-20; flat=np.exp(np.log(top).mean(0))/top.mean(0)
    # pitch strength: the autocorrelation peak between 70 and 500 Hz of 30 ms frames (low-passed at 1.5 kHz)
    lp=sg.sosfilt(sg.butter(4,1500,fs=sr,output='sos'),x); W=int(.03*sr); per=np.zeros(len(t))
    for i in range(len(t)):
        c=i*hop; seg=lp[max(0,c-W//2):c+W//2]
        if len(seg)<W or (seg**2).sum()<1e-8: continue
        seg=seg-seg.mean(); ac=np.correlate(seg,seg,'full')[len(seg)-1:]; ac/=ac[0]+1e-20; per[i]=ac[int(sr/500):int(sr/70)].max()
    hidb=10*np.log10(hi); active=10*np.log10(tot)>10*np.log10(tot.max())-45
    sib=(hidb>hidb.max()-28)&(10*np.log10(hi/mid)>-2)&(cen>4200)&(flat>0.18)&(per<0.55)&active
    sib=nd.binary_closing(sib,np.ones(5)); sib=nd.binary_opening(sib,np.ones(int(.018*sr/hop)))        # no gaps under 7 ms, nothing shorter than 18 ms
    return sib, active, sr, hop, 10*np.log10(hi), 10*np.log10(tot)
def score(path, dump, latency=768, hop=64):
    sib,active,sr,_,hidb,_=label(path,hop); g=np.fromfile(dump,dtype=np.float32); g=g[latency//hop:][:len(sib)]; n=min(len(g),len(sib)); sib=sib[:n]; active=active[:n]; g=g[:n]
    near=nd.binary_dilation(sib,np.ones(int(.016*sr/hop)*2+1))                   # 16 ms of grace either side
    on=g>0.5
    return dict(sibilant_share=100*sib.sum()/active.sum(), caught=100*(on&sib).sum()/max(1,sib.sum()), mean_cut_on_s=g[sib].mean(), false_on=100*(on&~near&active).sum()/max(1,(active&~near).sum()), mean_cut_elsewhere=g[active&~near].mean(), worst_elsewhere=np.percentile(g[active&~near],99))
if __name__=='__main__':
    for v in sys.argv[2:]:
        r=score(v, sys.argv[1]); print(v.split('/')[-1], ' '.join(f"{k} {x:.1f}" for k,x in r.items()))
