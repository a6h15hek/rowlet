import sys, os, json, argparse, numpy as np
sys.path.insert(0,"mww"); os.environ["TF_CPP_MIN_LOG_LEVEL"]="3"
import tensorflow as tf
from microwakeword import mixednet
from stream import Net, feats
R=sys.argv[1]; p=argparse.ArgumentParser(); mixednet.model_parameters(p); fl=p.parse_args(json.load(open("net.json"))); L=mixednet.spectrogram_slices_dropped(fl)+51
m=mixednet.model(fl,(L,40),1); m.load_weights(f"{R}/best.weights.h5"); net=Net(f"{R}/lexa.tflite"); z=np.load("words.npz")
for n in ("near_0","near_1","sentence_0","sentence_1","soft_0","soft_1","fan_1","usual_3"):
    x=z["x_"+n][0]; f=feats(np.concatenate([x[:4000]]*8+[x])); a=net.run(f)/255; W=[f[i-L:i] for i in range(L,len(f)+1,3)]; b=m.predict(np.stack(W),verbose=0)[:,0]; k=(L)//3; aa=a[-len(b):]
    print(n,len(f),'chip',np.round(a[-26:],2).tolist(),'\n        keras',np.round(b[-26:],2).tolist())
