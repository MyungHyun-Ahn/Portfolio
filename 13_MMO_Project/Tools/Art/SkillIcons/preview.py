"""Build the static layered mockup and animated cooldown proof from clean icons."""
from generate import ROOT,SKILLS
from PIL import Image, ImageDraw, ImageFont, ImageOps, ImageEnhance, ImageChops
import math,hashlib,json
W,H=960,540
box=80; step=90;x0=(W-3*step-box)//2;y0=H-2*box-10-32
keys='QWERASDF'; font=ImageFont.truetype('C:/Windows/Fonts/consolab.ttf',16)
base=Image.new('RGB',(W,H));d=ImageDraw.Draw(base)
for y in range(H):
    v=int(10*(1-y/H));d.line((0,y,W,y),fill=(8+v,15+v,22+v))
# Engraved topographic contours, deliberately quieter than the HUD.
for level in range(-9,36):
    pts=[]
    for x in range(-2,W+3,4):
        y=level*20+28*math.sin(x/88+level*.11)+11*math.sin(x/38-level*.08)+45*math.cos(x/190+level*.14);pts.append((x,y))
    d.line(pts,fill=(24,38,46),width=1)
for offset,col in [(13,'#36424a'),(11,'#131d26'),(8,'#68563d'),(7,'#121922')]:d.rounded_rectangle((x0-offset,y0-offset,W-x0+offset-1,H-32+offset-1),radius=8,fill=col)
labels=Image.new('RGBA',(W,H));text=ImageDraw.Draw(labels);tiles={};loc={};manifest={}
for i,k in enumerate(keys):
    x=x0+(i%4)*step;y=y0+(i//4)*step;loc[k]=(x,y);active=k in SKILLS
    for n,color in [(2,'#958267' if active else '#4c4944'),(1,'#24282d'),(0,'#101a24')]:d.rectangle((x-n,y-n,x+box+n-1,y+box+n-1),fill=color)
    if active:
        p=ROOT/'icons'/f'{k}_{SKILLS[k][0]}.png';im=Image.open(p);im.load();assert im.size==(768,768) and im.mode=='RGB';manifest[k]={'file':p.relative_to(ROOT).as_posix(),'size':im.size,'sha256':hashlib.sha256(p.read_bytes()).hexdigest()};tiles[k]=im.resize((box,box),Image.Resampling.LANCZOS);base.paste(tiles[k],(x,y))
    text.rounded_rectangle((x+3,y+box-23,x+22,y+box-4),radius=3,fill=(9,15,23,230),outline=('#c3a984' if active else '#52606a'));text.text((x+13,y+box-13),k,font=font,anchor='mm',fill=('#fff4db' if active else '#88949a'))
assert len(list((ROOT/'icons').glob('*.png')))==len(set(f['sha256'] for f in manifest.values()))==6
angles=[(math.atan2(xx+.5-box/2,box/2-yy-.5)/math.tau)%1 for yy in range(box) for xx in range(box)]
def recovery(progress):
    layer=Image.new('RGBA',(W,H));
    for k,tile in tiles.items():
        gray=ImageEnhance.Brightness(ImageOps.grayscale(tile)).enhance(.75).convert('RGBA');mask=Image.new('L',(box,box));mask.putdata([255 if a>=progress[k] else 0 for a in angles]);gray.putalpha(mask);layer.paste(gray,loc[k])
    return layer
base=base.convert('RGBA');layer=recovery(dict(Q=1,W=.30,E=.65,R=.78,A=.5,S=1));dest=ROOT/'preview';dest.mkdir(exist_ok=True);base.save(dest/'01_base.png');layer.save(dest/'02_recovery.png');labels.save(dest/'03_keys.png');compose=lambda l:Image.alpha_composite(Image.alpha_composite(base,l),labels);merged=compose(layer);merged.save(dest/'hotbar.png')
frames=[compose(recovery(dict.fromkeys(tiles,t/24))).crop((x0-14,y0-14,W-x0+14,H-18)) for t in range(25)];frames[0].save(dest/'recovery.png',save_all=True,append_images=frames[1:],duration=[400]+[65]*23+[650],loop=0)
with Image.open(dest/'recovery.png') as anim: assert anim.n_frames==25;animation_size=anim.size
parts=[Image.open(dest/n).convert('RGBA') for n in ['01_base.png','02_recovery.png','03_keys.png']];check=Image.alpha_composite(Image.alpha_composite(*parts[:2]),parts[2]);assert all(im.size==(W,H) for im in parts) and check.tobytes()==Image.open(dest/'hotbar.png').tobytes();assert all(layer.crop((*loc[k],loc[k][0]+box,loc[k][1]+box)).getchannel('A').getbbox() is None for k in 'DF');(ROOT/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n');print('Verified six distinct 768x768 RGB icons; 960x540 layer stack exactly matches preview; D/F have no recovery pixels;',animation_size,'25-frame APNG')
