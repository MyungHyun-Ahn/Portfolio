"""Run with host Python + Pillow. Disposable content-only editor, no UBT or source-project writes."""
import os, json, re, shutil, subprocess, tempfile, traceback
from pathlib import Path
ROOT=Path(__file__).resolve().parents[3]
GAME=ROOT/'Client/MMO_Client'
OUT=ROOT/'Build/Tests/QWENiagaraComparison'
SIZE=(800,450)

def capture(u):
    spec=json.loads((OUT/'settings.json').read_text())
    actors=u.get_editor_subsystem(u.EditorActorSubsystem)
    world=u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
    def spawn(cls, xyz, pitch=0,yaw=0):
        return actors.spawn_actor_from_class(cls,u.Vector(*xyz),u.Rotator(0,pitch,yaw),transient=True)
    floor=spawn(u.StaticMeshActor,(0,0,-10)).static_mesh_component
    floor.set_mobility(u.ComponentMobility.MOVABLE)
    floor.set_static_mesh(u.load_asset('/Engine/BasicShapes/Cube'))
    floor.set_world_scale3d(u.Vector(200,200,.2))
    floor.create_dynamic_material_instance(0).set_vector_parameter_value('Color',u.LinearColor(.45,.45,.45,1))
    spawn(u.DirectionalLight,(0,0,1400),-60,-30).light_component.set_intensity(100.)
    cam=spawn(u.SceneCapture2D,(-640,0,560),-36,0).capture_component2d
    cam.fov_angle=90;cam.capture_every_frame=False;cam.capture_on_movement=False
    u.get_editor_subsystem(u.UnrealEditorSubsystem).set_level_viewport_camera_info(cam.get_world_location(),cam.get_world_rotation())
    cam.capture_source=u.SceneCaptureSource.SCS_FINAL_COLOR_LDR
    rt=u.RenderingLibrary.create_render_target2d(world,*SIZE,u.TextureRenderTargetFormat.RTF_RGBA8);cam.texture_target=rt
    for cmd in ('r.EyeAdaptationQuality 0','r.DefaultFeature.AutoExposure 0','r.MotionBlurQuality 0','r.AntiAliasingMethod 1','r.Lumen.DiffuseIndirect.Allow 0','r.SSR.Quality 0'):
        u.SystemLibrary.execute_console_command(world,cmd)
    def snap(name):
        cam.capture_scene();u.RenderingLibrary.export_render_target(world,rt,str(OUT),name+'.png')
    systems={k:u.load_asset(v['system']) for k,v in spec.items()}; assert all(systems.values())
    for _ in range(40):yield
    snap('ground')
    for k,v in spec.items():
        for tuned in (False,True):
            a=spawn(u.NiagaraActor,v['offset'],0,65); c=a.get_component_by_class(u.NiagaraComponent)
            c.deactivate(); c.set_force_solo(True); c.set_editor_property('wait_for_compilation_on_activate',True);c.set_asset(systems[k])
            scale=v['scale'] if tuned else [1]*3;a.set_actor_scale3d(u.Vector(*scale))
            if tuned:
                for key,value in v['floats']:c.set_variable_float(key,value)
                for key,value in v['colors']:c.set_variable_linear_color(key,u.LinearColor(*value))
            if v['beam']:c.set_variable_vec3(v['beam'],u.Vector(600/scale[0],0,0))
            for _ in range(60):yield
            c.reinitialize_system();c.activate(True);c.set_component_tick_enabled(False)
            for n in range(1,20):
                t=n/30
                if a and t >= (v['duration'] if tuned else v['old']): actors.destroy_actor(a);a=None
                if a:
                    for _ in range(4):
                        c.advance_simulation(1,(v['rate'] if tuned else 1)/120);yield
                for _ in range(4):yield
                snap(f'{k}-{int(tuned)}-{n:02}')
    (OUT/'complete').touch()

def analyze():
    from PIL import Image,ImageDraw,ImageChops,ImageStat
    load=lambda name:Image.open(OUT/(name+'.png')).convert('RGB')
    configured=json.loads((OUT/'settings.json').read_text());base=load('ground'); rows={}; frames=[]
    for n in range(1,20):
        im=Image.new('RGB',(1200,754),'#19232e');d=ImageDraw.Draw(im); d.text((12,6),f'NIAGARA  |  old (left) / tuned (right)   |   t = {n/30:.3f} s   |   1/30 s sampling',font_size=19)
        for i,k in enumerate('QWE'):
            if k not in configured:
                d.text((12,47+i*228),k+'  |  mesh only - not captured',fill='white',font_size=18);continue
            for j in (0,1):
                pic=load(f'{k}-{j}-{n:02}');diff=ImageChops.difference(pic,base);r,g,b=diff.split();mask=ImageChops.lighter(r,ImageChops.lighter(g,b)).point(lambda x:255 if x>=12 else 0);area=mask.histogram()[255];lum=ImageStat.Stat(pic.convert('L'),mask).mean[0] if area else 0
                rows.setdefault(k+str(j),[]).append([n,area,round(lum,1)])
                # Fixed central crop at native pixel scale; raw frames retain full framing.
                im.paste(pic.crop((150,120,750,340)),(j*600,44+i*228));d.text((j*600+9,47+i*228),k+'  '+('TUNED' if j else 'OLD'),fill='black',font_size=16)
        frames.append(im)
    (OUT/'measurements.json').write_text(json.dumps({'floor_luma':ImageStat.Stat(base.convert('L')).median,'samples_frame_area_luma':rows},indent=1))
    missing=[k for k,v in rows.items() if max(x[1] for x in v)<=20];assert len(missing)<len(rows) and all(v[-1][1]<5 for v in rows.values()),rows
    if missing:
        for im in frames:ImageDraw.Draw(im).text((12,727),'NO VERIFIED SIGNAL: '+', '.join(missing)+'   |   blank rows are observations, not validated effects',fill='white',font_size=16)
    frames[0].save(OUT/'QWE.gif',save_all=True,append_images=frames[1:],duration=[100]*18+[600],loop=0,disposal=2)

def run():
    OUT.mkdir(parents=True,exist_ok=True);(OUT/'complete').unlink(missing_ok=True)
    cfg=(GAME/'Config/DefaultGame.ini').read_text(encoding='utf-8-sig');spec={}
    for k,old in zip('QWE',(.14,.26,.22)):
        s=re.search('^'+k+r'=([^\n]+)',cfg,re.M)[1]
        if 'System="' not in s:
            continue  # Mesh-only slots have no Niagara layer to capture.
        def vector(key):return [float(x.split('=')[1]) for x in re.search(key+r'=\(([^)]+)',s)[1].split(',')]
        spec[k]=dict(system=re.search(r'System="([^"]+)',s)[1],scale=vector('Scale'),offset=vector('Offset'),old=old,duration=float(re.search(r'DisplaySeconds=([\d.]+)',s)[1]),rate=float(re.search(r'PlaybackRate=([\d.]+)',s)[1]),floats=[(key,float(val)) for key,val in re.findall(r'\("(User\.[^"]+)",([\d.]+)\)',s)],colors=[(key,[float(x.split('=')[1]) for x in col.split(',')]) for key,col in re.findall(r'\("(User\.[^"]+)",\((R=[^)]+)',s)],beam=(re.findall(r'LocalBeamEnd="([^"]+)',s) or [None])[0]);assert 'Vectors=' not in s and 'Rotation=' not in s
    (OUT/'settings.json').write_text(json.dumps(spec,indent=2));exe=os.getenv('UE_EDITOR','C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe')
    with tempfile.TemporaryDirectory(prefix='qwe-isolated-') as tmp:
        p=Path(tmp)/'Capture.uproject';p.write_text(json.dumps({'FileVersion':3,'Plugins':[{'Name':n,'Enabled':True} for n in ('Niagara','PythonScriptPlugin')]}));shutil.copytree(GAME/'Content/Fab/CombatQWE',p.parent/'Content/Fab/CombatQWE');subprocess.run([exe,str(p),'/Engine/Maps/Entry','-d3d12','-RenderOffscreen','-unattended','-nop4','-nosound','-NoAutoSave','-NoLiveCoding','-NoSplash',f'-ExecutePythonScript={Path(__file__).resolve()}',f'-abslog={OUT}/capture.log'],env={**os.environ,'QWE_UE_RENDER':'1'},timeout=600,stdout=subprocess.DEVNULL,check=False); # Some editor installs fault after log closure. Require this run's completion marker and validate the pixels below.
    assert (OUT/'complete').is_file(),'See capture.log';analyze()
if os.getenv('QWE_UE_RENDER'):
    import unreal as u
    u.EditorPythonScripting.set_keep_python_script_alive(True);gen=capture(u)
    def tick(dt):
        if gen.gi_running:return
        try:next(gen);return
        except StopIteration:pass
        except Exception:u.log_error(traceback.format_exc())
        u.unregister_slate_post_tick_callback(handle);u.SystemLibrary.quit_editor()
    handle=u.register_slate_post_tick_callback(tick)
elif __name__=='__main__':run()
