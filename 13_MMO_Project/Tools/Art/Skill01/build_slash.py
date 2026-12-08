# Blender background script. Output is local to this source folder.
import bpy, math
from pathlib import Path
from math import sin, cos, pi
out = Path(__file__).resolve().parent
bpy.ops.wm.read_factory_settings(use_empty=True)
scene=bpy.context.scene
scene.render.fps=60
scene.frame_start=1
scene.frame_end=19
n=32
# Stagger a steel-blue wake, white cutting edge and detached gold filaments.
strips=[('Wake',0,1,.105,0,0),('Edge',.06,1,.019,.082,.002),('Echo',.10,.82,.016,-.11,-.009),('Ember',.54,.98,.013,.14,.014),('Splinter',.70,.95,.012,-.16,.02)]
verts=[]; faces=[]; slots=[]
for j,(_,a,b,w,y,z) in enumerate(strips):
    base=len(verts); verts.extend([(0,0,0)]*(2*n+2))
    for i in range(n):
        k=base+2*i;faces.extend([(k,k+1,k+3),(k,k+3,k+2)]);slots.extend([j,j])
m=bpy.data.meshes.new('Blade');m.from_pydata(verts,[],faces);m.update();obj=bpy.data.objects.new('GC_Skill01_Slash',m);scene.collection.objects.link(obj)
for name,*_ in strips: m.materials.append(bpy.data.materials.new(name))
for p,j in zip(m.polygons,slots):p.material_index=j
obj.shape_key_add(name='Basis')
for f in range(1,20):
    t=(f-1)/18; key=obj.shape_key_add(name='Strike%02d'%f)
    for j,(_,a,b,w,offset,lift) in enumerate(strips):
        head=min(1,max(0,(t-.035*j)/.55))**.74;tail=min(1,max(0,(t-.24-.014*j)/.67))**1.35
        for i in range(n+1):
            u=i/n;q=a+(b-a)*(tail+(head-tail)*u); taper=sin(pi*u)**.68; amp=max(0,head-tail)**.65
            x=-.90+1.0*q+.09*sin(pi*q); y=-.39+.84*q+.44*sin(pi*q)+offset*sin(pi*q); z=-.16+.37*q+.11*sin(pi*q)+lift
            for k in range(2):key.data[j*(2*n+2)+2*i+k].co=(x,y+(2*k-1)*w*taper*amp,z+(2*k-1)*w*.55*taper*amp)
    for ff,v in [(f-1,0),(f,1),(f+1,0)]:key.value=v;key.keyframe_insert(data_path='value',frame=ff)
scene.frame_set(1)
bpy.ops.wm.alembic_export(filepath=str(out/'GC_Skill01_Slash.abc'),start=1,end=19,face_sets=True,flatten=True,global_scale=100,as_background_job=False)
