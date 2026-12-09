"""blender -b -P build_meshes.py [-- output_directory]; never replace output."""
from pathlib import Path
import bpy, sys, random, json
from math import sin, cos, pi, radians
from mathutils import Vector
D=Path(sys.argv[sys.argv.index('--')+1]) if '--' in sys.argv else Path(__file__).resolve().parent
D.mkdir(parents=True,exist_ok=True)
keys=['Sweep','Pierce','PierceCast']
assert not any((D/n).exists() for n in ['AutoTarget.blend','preview_geometry.json']+['SM_'+k+'.fbx' for k in keys])
bpy.ops.wm.read_factory_settings(use_empty=True)
r=random.Random(9183); data={}
# 색/시간 좌표를 메시 자체에 구워 엔진과 프리뷰가 같은 형상을 사용한다.
hot=(1,.86,.54); gold=(1,.43,.025); copper=(.7,.075,.007); ivory=(1,.99,.86)
ice=(.68,.99,1); blue=(.007,.32,.71); aqua=(.025,.77,.95); deep=(.007,.11,.33)
def strip(fn,n):
    base=len(v)
    for i in range(n+1):
        for j in range(3):
            pos,col,age=fn(i/n,j/2);v.append(tuple(pos));c.append(col);u.append(max(.005,min(.995,age)))
        if i:
            for j in range(2):
                a=base+(i-1)*3+j;f.extend([(a,a+3,a+1),(a+1,a+3,a+4)])
def taper(t):return max(.0001,sin(pi*t))**.72
def arc(a,b,rad,w,z,shade,seed,rag=0):
    def section(t,s):
        angle=radians(a+(b-a)*t); k=taper(t); edge=.62+.20*sin(7*t+seed)+.12*sin(19*t+seed)
        radius=rad+(8*sin(4*t+seed)-w*(1-s)*(edge+rag*(abs(sin(21*t+seed))**5)))*k
        return (radius*cos(angle),radius*sin(angle),z+(.09*radius*sin(angle)+7*sin(5*t+seed)*k)+(s-.5)*w*.14*k),shade[int(2*s)],(angle+radians(60))/radians(120)
    strip(section,max(10,int(b-a)))
def helix(x0,x1,r0,r1,w,phase,turns,shade):
    def section(t,s):
        a=phase+turns*2*pi*t;rad=r0+(r1-r0)*t+(s-.5)*w*taper(t); x=x0+(x1-x0)*t
        return (x,rad*cos(a),rad*sin(a)*.78),shade[int(s*2)],x/600
    strip(section,100)
def ring(x,rad,width,a,b,shade,age):
    def section(t,s):
        q=a+(b-a)*t;R=rad-(1-s)*width*taper(t);return (x+R*.28*cos(q)+3*taper(t)*(1-s),R*cos(q),R*sin(q)*.83),shade[int(s*2)],age+.07*t
    strip(section,32)
def blade(x0,x1,width,height,shade,angle=0):
    def section(t,s):
        # 비대칭 단면과 중앙 용골로 창촉의 명암 면을 분리한다.
        k= (t/.19 if t<.19 else (1-t)/.81)**.88; y=(2*s-1)*width*k; z=(1-abs(2*s-1))*height*k
        return (x0+(x1-x0)*t,y*cos(angle)-z*sin(angle),y*sin(angle)+z*cos(angle)),shade[int(2*s)],(x0+(x1-x0)*t)/600
    strip(section,48)
for key in keys:
    v=[];c=[];u=[];f=[]
    span=[]
    cobalt=(.008,.045,.85); ink=(.005,.012,.15); sky=(.045,.40,1.); frost=(.55,.88,1.)
    violet=(.11,.007,.58); lilac=(.48,.19,1.); white=(.90,.92,1.)
    def ribbon(points,widths,colors,ages,window):
        start=len(v)
        for i,(x,y,z) in enumerate(points):
            prev=points[max(i-1,0)]; nxt=points[min(i+1,len(points)-1)]
            dx,dy=nxt[0]-prev[0],nxt[1]-prev[1]; length=max(.001,(dx*dx+dy*dy)**.5)
            for j,k in enumerate((-1.,-.65,.52,1.)):
                v.append((x-dy/length*k*widths[i],y+dx/length*k*widths[i],z+(1-abs(k))*widths[i]*.30));c.append(colors[j]);u.append(ages[i]);span.append(window)
            if i:
                for j in range(3):
                    n=start+4*(i-1)+j;f.extend([(n,n+4,n+1),(n+1,n+4,n+5)])
    if key=='Sweep':
        for j in range(12):
            t=j/11; ang=radians(-60+120*t); age=t*.79-.035
            def part(xys,ww,cc):
                pts=[(x*cos(ang)-y*sin(ang),x*sin(ang)+y*cos(ang),80+x*.06) for x,y in xys];ribbon(pts,ww,cc,[age]*len(pts),.075)
            part([(20,0),(48,0),(70,0)],[7,8,8],(ink,sky,cobalt,ink));part([(66,-39),(82,-24),(73,0),(82,24),(66,39)],[2,6,8,6,2],(ink,sky,frost,cobalt));part([(79,0),(102,0),(119,0),(145,0),(291,0),(349,0)],[9,25,18,20,11,.15],(ink,cobalt,sky,frost))
        for rad,w,offset in [(318,16,0),(279,8,.023),(212,5,.04)]:
            ts=[i/80 for i in range(81)]; angles=[radians(-60+120*t) for t in ts];ribbon([(rad*cos(q),rad*sin(q),76+rad*.06) for q in angles],[w*(.12+.88*taper(t)) for t in ts],(ink,cobalt,sky,frost),[t*.79+offset for t in ts],.21)
    elif key=='Pierce':
        pts=[(0,0,80)]+[(i*30,r.uniform(-33,33),80+r.uniform(-19,19)) for i in range(1,20)]+[(600,0,80)]
        def bolt(pp,w,cc):
            ages=[x/600*.67-.04 for x,y,z in pp]; ribbon(pp,[w*(1-.55*i/(len(pp)-1)) if i<len(pp)-1 else .2 for i in range(len(pp))],cc,ages,.36)
        bolt(pts,17,(violet,lilac,white,violet));bolt([(x,y,z+2) for x,y,z in pts],4,(lilac,white,white,lilac))
        for j in range(2,17,2):
            x,y,z=pts[j];sgn=(-1)**(j//2);pp=[pts[j],(x+17,y+sgn*31,z+8),(x+39,y+sgn*23,z+18),(x+71,sgn*74,z+9),(x+89,sgn*66,z+26)];bolt(pp,6,(violet,lilac,white,lilac))
        sy=150/(max(q[1] for q in v)-min(q[1] for q in v));v=[(max(0,min(600,x)),y*sy,z) for x,y,z in v]
    else:
        for i in range(14):
            ang=2*pi*i/14; pts=[]
            for j,radius in enumerate([65,46,50,23,4]):
                q=ang+[0,.12,-.15,.17,0][j];pts.append((29+radius*cos(q),radius*sin(q),82+radius*.36*sin(ang*2)+j))
            age=i%4*.11; ribbon(pts,[1,4,5,6,2],(violet,lilac,white,sky),[age+j*.045 for j in range(5)],.52)
    mesh=bpy.data.meshes.new(key);mesh.from_pydata([tuple(a*.01 for a in p) for p in v],[],f);mesh.update();obj=bpy.data.objects.new('SM_'+key,mesh);bpy.context.collection.objects.link(obj)
    colors=mesh.color_attributes.new(name='Heat',type='BYTE_COLOR',domain='POINT');uv=mesh.uv_layers.new(name='PhaseMap')
    for i,col in enumerate(c):colors.data[i].color=(*col,1)
    for l in mesh.loops:uv.data[l.index].uv=(u[l.vertex_index],1-span[l.vertex_index])
    m=bpy.data.materials.new('Studio_'+key);m.use_nodes=True;n=m.node_tree.nodes;links=m.node_tree.links;em=n.new('ShaderNodeEmission');at=n.new('ShaderNodeVertexColor');at.layer_name='Heat';links.new(at.outputs[0],em.inputs[0]);links.new(em.outputs[0],n.get('Material Output').inputs[0]);obj.data.materials.append(m)
    bpy.ops.object.select_all(action='DESELECT');obj.select_set(True);bpy.context.view_layer.objects.active=obj
    bpy.ops.export_scene.fbx(filepath=str(D/(obj.name+'.fbx')),use_selection=True,axis_forward='Y',axis_up='Z',mesh_smooth_type='FACE',colors_type='LINEAR',use_mesh_modifiers=False,bake_anim=False)
    data[key]={'v':v,'f':f,'c':c,'u':u,'span':span};obj.hide_set(key!='Sweep');obj.hide_render=key!='Sweep'
bpy.context.scene.world=bpy.data.worlds.new('Studio');bpy.ops.wm.save_as_mainfile(filepath=str(D/'AutoTarget.blend'));(D/'preview_geometry.json').write_text(json.dumps(data,separators=(',',':')))
