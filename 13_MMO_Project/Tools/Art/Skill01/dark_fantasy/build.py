"""Run in background Blender; writes centimetre Alembic, then stages its reimport."""
from pathlib import Path
import bpy, math, json, os, tempfile, subprocess, random
from math import sin,cos,pi
from mathutils import Vector
D=Path(__file__).resolve().parent
ABC=D/'GC_Skill01_BlackHone.abc'
look=json.loads((D/'look.json').read_text()); names=list(look)
bpy.ops.wm.read_factory_settings(use_empty=True)
s=bpy.context.scene;s.render.fps=60;s.frame_end=19
N=40
# Six material regions; two broken wisps plus three isolated flecks.
strips=[0,1,2,3,4,4,5,5,5]; verts=[];faces=[];slots=[]
for j,slot in enumerate(strips):
 for i in range(N):
  v=j*2*(N+1)+2*i;faces.extend([(v,v+2,v+1),(v+2,v+3,v+1)]);slots.extend([slot]*2)
verts=[(0,0,0)]*(2*(N+1)*len(strips));m=bpy.data.meshes.new('Hone');m.from_pydata(verts,[],faces);m.update();ob=bpy.data.objects.new('BlackHone',m);s.collection.objects.link(ob)
for n in names:m.materials.append(bpy.data.materials.new(n))
for p,i in zip(m.polygons,slots):p.material_index=i
ob.shape_key_add(name='Basis')
def sat(x):return min(1,max(0,x))
def path(q):return Vector((-.86+1.40*q,.22*sin(pi*q)-.28*q,.63-.96*q+.15*sin(pi*q)))
for f in range(1,20):
 key=ob.shape_key_add(name='Sample%02d'%f)
 for j in range(len(strips)):
  h=sat((f-1-[0,0,1,1,2,3,6,8,7][j])/[8,8,7,9,10,10,8,7,7][j]);t=sat((f-[5,5,5,6,7,8,8,10,9][j])/[9,9,6,11,12,11,8,8,8][j]);h=max(t,h);span=h-t
  for i in range(N+1):
   u=i/N;q=t+span*u;profile=sin(pi*u)**.62*(.75+.25*u);w=profile*span**.65
   p=path(q); amp=sin(pi*q);rag=(.7+.22*sin(18*q+.4)+.08*cos(31*q))
   if j<3:
    low,high=[(-.10*rag,.045),(-.025+.012*sin(19*q),.045),(.043,.064)][j]; p.y-=.006*j
   elif j<6:
    p=path(.82*q+.035*(j-3));p.z+=amp*(.075+.048*(j-3)+.035*sin(15*q+j)+.016*cos(24*q));p.y+=.035*j;low,high=-.048*rag/(j-2),.033*rag/(j-2)
   else:
    a=j-6;p=path(.34+.18*a+.23*h);p.z+=.12+.12*sin(pi*h)-.07*a;p.y-=.11+.08*a;p.x+=(u-.5)*.066*span;low,high=-.014,.014
   for k,b in enumerate((low,high)):
    d=w*b;key.data[2*((N+1)*j+i)+k].co=p+Vector((.37*d,.18*d,d))
 for ff,v in [(f-1,0),(f,1),(f+1,0)]:key.value=v;key.keyframe_insert(data_path='value',frame=ff)
s.frame_set(1);bpy.ops.wm.alembic_export(filepath=str(ABC),start=1,end=19,face_sets=True,global_scale=100,flatten=True,as_background_job=False)
bpy.ops.object.select_all(action='SELECT');bpy.ops.object.delete();bpy.ops.wm.alembic_import(filepath=str(ABC),scale=.01,as_background_job=False);fx=next(o for o in s.objects if o.type=='MESH');assert {a.name for a in fx.data.materials}==set(names)
def shade(n,c,met=0,rough=.65,alpha=1):
 mat=bpy.data.materials.get(n) or bpy.data.materials.new(n);mat.use_nodes=True;b=mat.node_tree.nodes.get('Principled BSDF');
 for k,v in [('Base Color',(*c,1)),('Metallic',met),('Roughness',rough),('Alpha',alpha)]:b.inputs[k].default_value=v
 mat.diffuse_color=(*c,alpha);return mat
for n,args in look.items():shade(n,*args)
report={}
for f in range(1,20):
 s.frame_set(f);ev=fx.evaluated_get(bpy.context.evaluated_depsgraph_get());mesh=ev.to_mesh();areas={n:0. for n in names}
 for p in mesh.polygons:areas[mesh.materials[p.material_index].name]+=p.area
 report[f]=areas;ev.to_mesh_clear()
for n in names:assert report[1][n]<1e-4 and report[19][n]<1e-4 and max(a[n] for a in report.values())>1e-4
(D/'cache_check.json').write_text(json.dumps(report,indent=2));exec(compile((D/'stage.py').read_text(),str(D/'stage.py'),'exec'))
