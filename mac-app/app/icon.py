# Draws the icon of the app: Rowlet's two eyes on its dark display. Needs Pillow. The result, Rowlet.icns, is already here
from PIL import Image, ImageDraw
S=1024; W=S*2; im=Image.new('RGBA',(W,W),(0,0,0,0)); d=ImageDraw.Draw(im); m=int(W*.095)
d.rounded_rectangle([m,m,W-m,W-m],radius=int(W*.185),fill=(17,24,39,255),outline=(56,72,102,255),width=int(W*.012))
for cx in (.335,.665):
    d.rounded_rectangle([W*(cx-.125),W*.345,W*(cx+.125),W*.635],radius=int(W*.105),fill=(125,235,255,255))
    d.ellipse([W*(cx+.01),W*.385,W*(cx+.075),W*.45],fill=(255,255,255,255))
im=im.resize((S,S),Image.LANCZOS); im.save('app/Rowlet.png'); im.save('app/Rowlet.icns',sizes=[(16,16),(32,32),(64,64),(128,128),(256,256),(512,512),(1024,1024)])
