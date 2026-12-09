"""From the repo root: python Tools/Art/AutoTarget/capture_ue_gameplay_sheet.py
Host: Windows, Python + Pillow, UE 5.8 (override executable with UE_EDITOR).
Only transient actors in a separate editor on /Engine/Maps/Entry; never save a level.
"""
import os
from pathlib import Path
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
PROJECT = HERE.parents[2] / 'Client/MMO_Client/MMO_Client.uproject'
ROWS = [('Sweep', 'SM_Sweep'), ('Pierce windup', 'SM_PierceCast'), ('Pierce release', 'SM_Pierce')]
PHASES = (.10, .28, .52, .90)
W, H = 640, 360


def capture(u, dest):
    actors = u.get_editor_subsystem(u.EditorActorSubsystem)
    world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
    assert world.get_path_name().startswith('/Engine/Maps/Entry.'), world.get_path_name()
    def spawn(cls, xyz, pitch=0, yaw=0):
        return actors.spawn_actor_from_class(cls, u.Vector(*xyz), u.Rotator(0, pitch, yaw), transient=True)
    def mesh(name, xyz, scale):
        comp = spawn(u.StaticMeshActor, xyz).static_mesh_component
        comp.set_mobility(u.ComponentMobility.MOVABLE)
        comp.set_static_mesh(u.load_asset(name))
        comp.set_world_scale3d(u.Vector(*scale))
        comp.set_cast_shadow(False)
        return comp
    # Neutral paving, including a continuous base visible between individual slabs.
    stone = '/Engine/BasicShapes/Cube'
    mesh(stone, (0,0,-13), (400,400,.2))
    for i in range(-5,13):
        for j in range(-7,8):
            tile = mesh(stone, (240*i+120*(j%2),160*j,-6), (2.39,1.59,.12))
            mat = tile.create_dynamic_material_instance(0)
            v = .38 + .012*((i*17+j*11)%5)
            mat.set_vector_parameter_value('Color', u.LinearColor(v*1.04,v,v*.94,1))
    sun = spawn(u.DirectionalLight, (0,0,1500), -60, -32)
    sun.light_component.set_intensity(35.)
    # Gameplay-scale orbit, pitched slightly farther down to keep ground in frame.
    cam = spawn(u.SceneCapture2D, (-710,0,545), -34, 0).capture_component2d
    cam.fov_angle = 84
    cam.capture_every_frame = False
    cam.capture_on_movement = False
    cam.capture_source = u.SceneCaptureSource.SCS_FINAL_COLOR_LDR
    target = u.RenderingLibrary.create_render_target2d(world,W,H,u.TextureRenderTargetFormat.RTF_RGBA8)
    cam.texture_target = target
    for cmd in ('r.EyeAdaptationQuality 0','r.DefaultFeature.AutoExposure 0','r.MotionBlurQuality 0','r.AntiAliasingMethod 1','r.Lumen.DiffuseIndirect.Allow 0'):
        u.SystemLibrary.execute_console_command(world,cmd)
    def snap(name):
        cam.capture_scene()
        u.RenderingLibrary.export_render_target(world,target,str(dest),name+'.png')
    for _ in range(20): yield
    snap('ground')
    for row, (_, name) in enumerate(ROWS):
        comp = mesh('/Game/VFX/AutoTarget/'+name,(0,-100,0),(1,1,1))
        comp.get_owner().set_actor_rotation(u.Rotator(0,0,52),False)
        mid = comp.create_dynamic_material_instance(0)
        for col, phase in enumerate(PHASES):
            mid.set_scalar_parameter_value('Phase',phase)
            for _ in range(8): yield
            snap(f'{row}-{col}')
        actors.destroy_actor(comp.get_owner())
    (dest/'complete').touch()


def run():
    from PIL import Image, ImageDraw, ImageChops, ImageStat
    exe = os.environ.get('UE_EDITOR',r'C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe')
    with tempfile.TemporaryDirectory(prefix='autotarget-render-') as tmp:
        d = Path(tmp)
        log = PROJECT.parent/'Saved/Logs/AutoTargetSceneCapture.log'
        subprocess.run([exe,str(PROJECT),'/Engine/Maps/Entry','-d3d12','-RenderOffscreen','-unattended','-nosplash','-nop4','-nosound','-NoAutoSave','-EnablePlugins=PythonScriptPlugin',f'-ExecutePythonScript={Path(__file__).resolve()}',f'-abslog={log}'],env={**os.environ,'AUTOTARGET_RENDER_JOB':tmp},stdout=subprocess.DEVNULL,check=True,timeout=600)
        if not (d/'complete').exists(): raise RuntimeError(f'Capture failed: {log}')
        def frame(name):
            return Image.open(d/(name+'.png')).convert('RGB')
        base = frame('ground')
        sheet = Image.new('RGB',(4*W,3*(H+36)+50),'#16212b')
        draw = ImageDraw.Draw(sheet)
        draw.text((16,10),'AUTO TARGET   /   UE SCENE CAPTURE     |     gameplay-scale perspective     |     normalized material phase',fill='white',font_size=23)
        for row,(label,_) in enumerate(ROWS):
            last = None
            for col,phase in enumerate(PHASES):
                im = frame(f'{row}-{col}')
                if im.size != (W,H) or not ImageChops.difference(im,base).getbbox() or (last and not ImageChops.difference(im,last).getbbox()):
                    raise ValueError(f'Missing or invariant effect: {label} {phase}')
                last = im
                x,y = col*W,50+row*(H+36)
                draw.text((x+12,y+6),f'{label}    /    {phase:.0%}',fill='#e2eaf2',font_size=19)
                sheet.paste(im,(x,y+36))
        output = HERE/'AutoTarget_UE_Gameplay_Phases.png'
        sheet.save(output)
        print(output)


if os.environ.get('AUTOTARGET_RENDER_JOB'):
    import unreal
    unreal.EditorPythonScripting.set_keep_python_script_alive(True)
    frames=capture(unreal,Path(os.environ['AUTOTARGET_RENDER_JOB']))
    def tick(delta):
        try: next(frames)
        except StopIteration:
            unreal.unregister_slate_post_tick_callback(handle)
            unreal.SystemLibrary.quit_editor()
    handle=unreal.register_slate_post_tick_callback(tick)
elif __name__ == '__main__':
    run()
