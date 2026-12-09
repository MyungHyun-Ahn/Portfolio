"""python render_preview.py: orthographic study of the exported Blender triangles."""
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont,ImageFilter,ImageChops
import json,math
D=Path(__file__).resolve().parent
# 새 메시로 원본 형상 프리뷰를 갱신한다.
geo=json.loads((D/'preview_geometry.json').read_text());W,H=900,450
font=lambda size: ImageFont.truetype('C:/Windows/Fonts/segoeui.ttf',size)
title=font(25);small=font(13);label=font(16)
def smooth(a,b,x):
    t=max(0,min(1,(x-a)/(b-a)));return t*t*(3-2*t)
def project(k,v):
    x,y,z=v
    if k=='Sweep':return 225+y*.65,333-x*.46-z*.39
    return 465+x*.64+y*.12,273-x*.10+y*.29-z*.53
tri={}
for k,g in geo.items():
    P=[project(k,v) for v in g['v']];tri[k]=[]
    for face in g['f']:
        color=tuple(sum(g['c'][i][j] for i in face)/3 for j in range(3));uv=sum(g['u'][i] for i in face)/3;tri[k].append(([P[i] for i in face],color,uv,g['span'][face[0]]))
base=Image.new('RGB',(W,H),'#0c151e');d=ImageDraw.Draw(base)
d.text((24,12),'AUTO TARGET   /   MOTION STUDY',font=title,fill='#e2ebed');d.text((26,51),'COMBAT EFFECTS     /     ORTHOGRAPHIC     /     CASTER-LOCAL',font=small,fill='#92a7ad');d.line((24,79,876,79),fill='#3b4d56');d.line((450,94,450,402),fill='#273943');d.text((24,94),'01   /   SWEEP',font=label,fill='#4596ff');d.text((466,94),'02   /   PIERCE',font=label,fill='#95eaff');d.text((24,398),'120 DEG     /     R 350 CM     /     260 MS',font=small,fill='#abb9bf');d.text((466,398),'600 x 150 CM     /     600 MS CAST + 220 MS RELEASE',font=small,fill='#abb9bf')
for key in ['Sweep','Pierce']:
    x,y=project(key,(0,0,0));d.ellipse((x-4,y-2,x+4,y+2),outline='#647b82');d.line((x-9,y,x+9,y),fill='#52616e')
def render(phases):
    fx=Image.new('RGB',base.size);draw=ImageDraw.Draw(fx)
    for k,phase in phases.items():
        if not 0<phase<1:continue
        for poly,col,u,span in tri[k]:
            a=max(0,min(1,85*min(phase-u,span-phase+u)));rgb=tuple(min(255,int(255*(a*q)**.59)) for q in col)
            if max(rgb)>1:draw.polygon(poly,fill=rgb)
    halo=Image.blend(Image.new('RGB',base.size),fx.filter(ImageFilter.GaussianBlur(7)),.70);return ImageChops.add(ImageChops.add(base,halo),fx)
peak=render({'Sweep':.5,'Pierce':.5});peak.save(D/'AutoTarget_Peak.png');frames=[]
for i in range(60):
    t=i*25;frames.append(render({'Sweep':(t-600)/260,'PierceCast':t/600,'Pierce':(t-600)/220}).quantize(colors=192,method=Image.Quantize.MEDIANCUT))
frames[0].save(D/'AutoTarget_Preview.gif',save_all=True,append_images=frames[1:],duration=[20,30]*30,loop=0,disposal=2,optimize=False)
