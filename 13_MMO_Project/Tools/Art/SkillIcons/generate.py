"""Run with ComfyUI's Python: python generate.py. See README.md."""
from pathlib import Path
import os, sys, math, random
from PIL import Image, ImageDraw, ImageFilter, ImageChops, ImageOps
ROOT=Path(__file__).resolve().parent
SKILLS=dict(Q=('single_slash','one razor thin diagonal crescent cut sweeping from lower left to upper right'),W=('wide_sweep','broad horizontal fan-shaped crescent of cutting wind with parallel sweep trails'),E=('piercing_thrust','one long narrow faceted lance of light thrusting straight right through a shock ring'),R=('fire_pillar','a tall twisting vertical column of golden flame erupting from a molten floor'),A=('spinning_slash','three curved scythe trails rotating around a dark hollow center, circular vortex'),S=('fireball','a spherical blazing fireball hurtling toward lower right with trailing flame tongues'))
N=768

def guide(k):
    hot=k in 'RS'; colors=('#9b2a12','#ff701c','#ffdb68','#fff1ac') if hot else ('#075d85','#28afcf','#9ef5ef','#edfffa'); rng=random.Random(893+ord(k)); bg=Image.new('RGB',(N,N),'#111222' if hot else '#0a1a28'); fx=Image.new('RGB',bg.size); d=ImageDraw.Draw(fx)
    def poly(p,c): d.polygon([(round(x*N),round(y*N)) for x,y in p], fill=c)
    def stroke(fn,width,c):
        l=[];r=[]
        for i in range(131):
            t=i/130;x,y=fn(t);a,b=fn(t+.0001);v=math.hypot(a-x,b-y) or 1;w=width*math.sin(math.pi*t)**.78;u=-(b-y)/v*w;z=(a-x)/v*w;l.append((x+u,y+z));r.append((x-u,y-z))
        poly(l+r[::-1],c)
    if k=='Q':
        for o,w,c in [(0,.066,colors[1]),(-.024,.021,colors[3]),(.091,.009,colors[0])]:stroke(lambda t:(.11+.78*t,.88-.76*t**1.65+o),w,c)
    if k=='W':
        for o,w,c in [(0,.095,colors[1]),(.035,.026,colors[2]),(-.12,.019,colors[1]),(-.20,.009,colors[0])]:stroke(lambda t:(.055+.89*t,.37+.31*math.sin(math.pi*t)+.08*t+o),w,c)
    if k=='E':
        for dx in [0,.09]:d.ellipse([(N*(.51+dx),N*.25),(N*(.68+dx),N*.72)],outline=colors[0],width=9)
        poly([(.05,.60),(.56,.43),(.95,.41),(.55,.55)],colors[1]);poly([(.05,.60),(.58,.48),(.95,.41),(.56,.43)],colors[3])
    if k=='A':
        for i in range(3):
            def arc(t):
                a=math.tau*(i/3+.39*t);v=.19+.23*t;return (.5+v*math.cos(a),.5+.88*v*math.sin(a))
            stroke(arc,.049,colors[1]);stroke(lambda t:(arc(t)[0],arc(t)[1]-.015),.014,colors[3])
    if k=='R':
        d.ellipse([N*.21,N*.78,N*.79,N*.92],outline=colors[1],width=12)
        for x,h,w,c in [(.44,.64,.13,0),(.56,.79,.105,1),(.41,.46,.088,1),(.53,.55,.067,2),(.48,.28,.042,3)]:stroke(lambda t:(x+.055*math.sin(t*7+x*14)*t,.86-h*t),w,colors[c])
    if k=='S':
        for o,w,c in [(-.08,.10,0),(.04,.115,1),(.13,.045,2)]:stroke(lambda t:(.10+.62*t,.10+.55*t+o+.055*math.sin(t*6)),w,colors[c]);
        for x,y,v,c in [(.64,.62,.218,0),(.65,.62,.186,1),(.68,.65,.136,2),(.69,.66,.088,3)]:d.ellipse([(N*(x-v),N*(y-v)),(N*(x+v),N*(y+v))],fill=colors[c])
    for _ in range(64):
        x,y=rng.uniform(.06,.94),rng.uniform(.07,.93);s=rng.uniform(.001,.006);poly([(x,y-s*2),(x+s,y),(x,y+s*2),(x-s,y)],rng.choice(colors[:2]))
    return ImageChops.screen(bg,ImageChops.screen(fx,fx.filter(ImageFilter.GaussianBlur(19))))

def main():
    import torch,numpy as np
    home=Path(os.environ['LOCALAPPDATA'])/'Comfy-Desktop';comfy=Path(os.getenv('COMFY_ROOT',home/'ComfyUI-Installs/ComfyUI/ComfyUI'));models=Path(os.getenv('COMFY_MODELS',home/'ComfyUI-Shared/models'));sys.path.insert(0,str(comfy));import nodes,folder_paths
    folder_paths.add_model_folder_path('checkpoints',str(models/'checkpoints'));name='sd_xl_base_1.0.safetensors';model,clip,vae=nodes.CheckpointLoaderSimple().load_checkpoint(name);out=ROOT/'icons';out.mkdir(exist_ok=True)
    enc=lambda text:nodes.CLIPTextEncode().encode(clip,text)[0]
    neg=enc('text, lettering, border, frame, hands, person, landscape, multiple panels, numbers, watermark, photographic, blurry')
    for k,(slug,desc) in SKILLS.items():
        im=guide(k); pos=enc('Hand painted high fantasy RPG ability icon, '+desc+', '+('amber vermilion and molten gold' if k in 'RS' else 'icy teal silver and cyan')+', bright sharp luminous core, layered painterly streaks, dark midnight background, one bold centered glyph, strong silhouette, rich chiaroscuro');latent=vae.encode(torch.from_numpy(np.array(im).astype(np.float32)/255)[None]);lat=nodes.KSampler().sample(model,76000+ord(k),24,6,'dpmpp_2m','karras',pos,neg,{'samples':latent},denoise=.64)[0];arr=vae.decode(lat['samples'])[0].detach().cpu().numpy();Image.fromarray(np.clip(arr*255,0,255).astype('uint8')).save(out/f'{k}_{slug}.png');print('Rendered',k,flush=True)
if __name__=='__main__':
    import torch
    with torch.inference_mode():main()
