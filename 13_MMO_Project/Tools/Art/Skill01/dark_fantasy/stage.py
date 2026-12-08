# Executed by build.py after validating the reimported cache. Preview-only objects.
import shutil
plate=shade('Brigandine',(.074,.095,.095),.49);cloth=shade('Leather',(.071,.040,.032));brass=shade('Rivets',(.30,.19,.091),.62);stone=shade('Mortar',(.072,.078,.079));blade=shade('PracticeIron',(.24,.265,.26),.57);wood=shade('TargetOak',(.17,.096,.052));linen=shade('Binding',(.32,.25,.16));visor=shade('Visor',(.013,.019,.020))
def piece(n,loc,sc,mat,box=False):
 if box:bpy.ops.mesh.primitive_cube_add(size=2,location=loc)
 else:bpy.ops.mesh.primitive_uv_sphere_add(segments=10,ring_count=6,location=loc)
 o=bpy.context.object;o.name=n;o.scale=sc;o.data.materials.append(mat);return o
def link(n,a,b,r,mat):
 a,b=Vector(a),Vector(b);o=piece(n,(a+b)/2,(r,r,(a-b).length*.52),mat);o.rotation_euler=(b-a).to_track_quat('Z','Y').to_euler();return o
random.seed(32);piece('Grout',(0,0,-1.26),(9,9,.18),stone,True)
for y in range(-5,6):
 for x in range(-4,5):
  c=random.uniform(.15,.205);tile=shade('Flag%d'%round(c*1000),(c*.88,c,c*1.04));piece('Flag',(x*1.17+.585*(y%2),y*.67,-1.085),(.579,.328,.035),tile,True)
# Individual helmet, bevor, tabard, greaves and articulated weapon arm.
for side in [-1,1]:
 hip=(-1.05,.13*side,-.26);k=(-1.08+side*.18,.18*side,-.57);boot=(-1.1+side*.28,.21*side,-.93);link('Thigh',hip,k,.14,cloth);link('Greave',k,boot,.103,plate);piece('Boot',(boot[0]+.06,boot[1],-.965),(.17,.102,.083),cloth)
piece('Tabard',(-1.05,0,-.19),(.22,.235,.25),cloth);piece('Cuirass',(-1.06,0,.08),(.205,.26,.34),plate);piece('Girdle',(-1.05,0,-.14),(.204,.25,.065),brass);piece('Gorget',(-1.06,0,.345),(.16,.178,.10),brass);piece('Helm',(-1.04,0,.52),(.159,.15,.204),plate);piece('Sight',(-.948,-.07,.544),(.09,.112,.031),visor)
link('Off arm',(-1.1,.20,.25),(-.92,.29,-.04),.095,plate);link('Off wrist',(-.92,.29,-.04),(-.77,.25,.07),.072,cloth)
shoulder=Vector((-1.035,-.19,.26));piece('Pauldron',shoulder,(.173,.16,.155),plate)
# One timber pell, struck at the near side.
link('Target post',(.48,.12,-1.06),(.48,.12,.65),.14,wood);piece('Padded pell',(.48,.12,.02),(.18,.18,.43),linen)
for z in [-.23,.23]:piece('Leather band',(.48,.12,z),(.163,.168,.047),cloth)
arm=[]
for n,r,ma in [('Rerebrace',.093,plate),('Vambrace',.075,cloth),('Grip',.036,cloth),('Crosspiece',.034,brass),('Practice blade',.048,blade)]:arm.append(piece(n,shoulder,(r,r,1),ma))
def pose(f):
 q=sat((f-1)/8);tip=path(q);tip.y-=.055
 if f<1:tip+=Vector((.70,0,-.52))*sat((1-f)/14)
 if f>9:tip+=Vector((-.69,0,.64))*sat((f-12)/20)
 vec=(tip-shoulder).normalized();hand=tip-vec*.64;el=(shoulder+hand)*.5+Vector((-.11,-.09,-.13));axis=Vector((-vec.z,0,vec.x));pairs=[(shoulder,el),(el,hand),(hand-vec*.065,hand+vec*.045),(hand+vec*.06-axis*.11,hand+vec*.06+axis*.11),(hand+vec*.055,tip)]
 for o,(a,b) in zip(arm,pairs):
  o.location=(a+b)*.5;o.rotation_euler=(b-a).to_track_quat('Z','Y').to_euler();o.scale.z=(b-a).length*.52
  for k in ['location','rotation_euler','scale']:o.keyframe_insert(data_path=k,frame=f)
for f in range(-13,38):pose(f)
target=Vector((-.29,0,-.09));bpy.ops.object.camera_add(location=(2.0,-8,4.25));cam=bpy.context.object;cam.rotation_euler=(target-cam.location).to_track_quat('-Z','Y').to_euler();cam.data.type='ORTHO';cam.data.ortho_scale=5.45;s.camera=cam
for loc,e,size,col in [((-3,-4,7),620,4,(1,.86,.73)),((2,3,5),850,3,(.77,.87,1))]:
 bpy.ops.object.light_add(type='AREA',location=loc);l=bpy.context.object;l.data.energy=e;l.data.shape='DISK';l.data.size=size;l.data.color=col;l.rotation_euler=(target-l.location).to_track_quat('-Z','Y').to_euler()
s.world=bpy.data.worlds.new('Clouded sky');s.world.color=(.24,.24,.24);s.render.engine='CYCLES';s.cycles.samples=8;s.cycles.use_denoising=True;s.cycles.seed=5;s.render.resolution_x=640;s.render.resolution_y=360;s.render.resolution_percentage=100;s.frame_start=0;s.frame_end=37;s.frame_set(8)
# Store the cache relatively, so the scene travels with the ABC.
for c in bpy.data.cache_files:c.filepath='//'+ABC.name
bpy.context.preferences.filepaths.save_version=0;bpy.ops.wm.save_as_mainfile(filepath=str(D/'BlackHone_Study.blend'),relative_remap=False)
bpy.ops.wm.open_mainfile(filepath=str(D/'BlackHone_Study.blend'));s=bpy.context.scene;s.frame_set(8);test=bpy.data.objects['BlackHone'].evaluated_get(bpy.context.evaluated_depsgraph_get());assert sum(p.area for p in test.data.polygons)>0.01
with tempfile.TemporaryDirectory() as folder:
 for i,f in enumerate(range(-13,38,2)):
  s.frame_set(f);s.render.filepath=str(Path(folder)/('%03d.png'%i));bpy.ops.render.render(write_still=True)
 ff=shutil.which('ffmpeg');seq=['-framerate','30','-i',str(Path(folder)/'%03d.png')];base=[ff,'-loglevel','error','-y']
 subprocess.run(base+seq+['-c:v','libx264','-pix_fmt','yuv420p','-crf','15','-movflags','+faststart',str(D/'BlackHone_Proxy.mp4')],check=True)
 subprocess.run(base+seq+['-filter_complex','split[a][b];[a]palettegen[p];[b][p]paletteuse=dither=bayer','-loop','0',str(D/'BlackHone_Proxy.gif')],check=True)
