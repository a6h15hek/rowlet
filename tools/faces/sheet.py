"""story.txt -> a sheet with all pictures of the face. usage: sheet.py story.txt FPS SEED out.png WIDTH (of one picture) COLUMNS"""
import sys, subprocess, numpy as np, json
from PIL import Image
s, fps, seed, out, w, cols = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4], int(sys.argv[5]), int(sys.argv[6]); W, H = 768, 384
r = subprocess.run(['./story', fps, seed], stdin=open(s), capture_output=True).stdout; x = np.frombuffer(r, np.uint8).reshape(-1, H, W); n = len(x); h = w // 2; S = Image.new('L', (cols * w, (n + cols - 1) // cols * h))
for i in range(n): S.paste(Image.fromarray(x[i]).resize((w, h), Image.LANCZOS), (i % cols * w, i // cols * h))
S.save(out); print(out, n, S.size)
