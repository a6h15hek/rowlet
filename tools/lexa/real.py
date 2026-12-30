"""The real test: whole recordings of the owner, cleaned like on the chip, one after the other. usage: real.py FILE.tflite ..."""
import sys, numpy as np, os, json
from scipy.signal import fftconvolve
from stream import Net, feats, mean, hits
D=os.environ.get("CALLS","calls/"); z=np.load("words.npz"); names=[str(n) for n in z["names"]]; F=["near","usual","vary","soft","far","fan","sentence"]
if not os.path.exists("where.json"):
    W={}
    for f in F:
        r=np.fromfile(D+f+".raw","<i4").reshape(-1,2)[:,0].astype(np.float64)/65536; W[f]=[]
        for n in names:
            if not n.startswith(f): continue
            x=z["x_"+n][0].astype(np.float64); x=x-x.mean(); c=fftconvolve(r,x[::-1],"valid"); e=np.sqrt(np.maximum(np.convolve(r**2,np.ones(len(x)),"valid"),1)*np.sum(x**2)); q=c/e; k=int(np.argmax(q)); W[f].append((n,(k+1600)/16000,(k+1600+int(z["length"][names.index(n)]))/16000,round(float(q[k]),3)))
    json.dump(W,open("where.json","w")); print({f:min(w[3] for w in W[f]) for f in F})
W=json.load(open("where.json"))
def gate(L,t):                                                     # the same rule as in body.cpp: a short pause before the name
    w=L[max(0,t-90):t-1]; top=w.max() if len(w) else 0; run=best=0
    for i in range(40,170):
        if t-i>=0 and L[t-i]<top-11: run+=1; best=max(best,run)
        else: run=0
    return best>=14
if __name__=="__main__":
    talk=np.load("feat/talk_100.npy",mmap_mode="r"); h=len(talk)/360000; TL=None
    for f in sys.argv[1:]:
        net=Net(f); P={k:net.run(feats(np.fromfile(f"/tmp/c_{k}.pcm","<i2"))) for k in F}; T=net.run(talk[:].astype(np.float32)*.0390625); X={k:net.run(feats(np.fromfile(f"/tmp/c_{k}.pcm","<i2"))) for k in ("words","whistle","over")}
        LV={k:np.fromfile(f"/tmp/e_{k}.bin","<f4").reshape(-1,4)[:,0] for k in F}
        # loudness of the talk, from what the network sees (about 10 dB = 23 steps of 0.039*...): log energy per look
        if TL is None: a=talk[:].astype(np.float32)*.0390625; TL=np.log2(np.mean(np.exp2(np.minimum(a,26)/1.0),1)+1)*1.0
        print(f)
        for w in (3,4,5,6):
            for th in (.5,.6,.7,.8,.9,.95):
                R={}; D_=[]; G=0
                for k in F:
                    m=mean(P[k],w); hh=np.array(hits(m,th,25))*.03+.03; ok=0
                    for n,a,b,_ in W[k]:
                        c=[t for t in hh if a<t<b+.75]
                        if c: ok+=1; D_.append(c[0]-b); G+=gate(LV[k],int(c[0]*100))
                    R[k]=f"{ok}/{len(W[k])}"; 
                tot=sum(int(v.split('/')[0]) for v in R.values()); hits_t=hits(mean(T,w),th)
                print(f"  window {w} limit {th:.2f}: {tot}/61 ({' '.join(f'{k} {v}' for k,v in R.items())}), noticed {np.median(D_)*1000 if D_ else 0:.0f} ms after the word (slowest {max(D_)*1000 if D_ else 0:.0f}), pause rule keeps {G} | talk {len(hits_t)/h:.1f} an hour | similar words {len(hits(mean(X['words'],w),th))}, whistles {len(hits(mean(X['whistle'],w),th))}, over {len(hits(mean(X['over'],w),th))}")
