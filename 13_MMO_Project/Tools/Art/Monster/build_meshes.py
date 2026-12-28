"""blender -b --factory-startup --python-exit-code 1 -P build_meshes.py [-- 출력폴더]"""
from math import cos, pi, radians, sin
from pathlib import Path
import sys

import bpy


# M_MonsterAttack: 선형 RGB 정점 색을 쓴다. UE의 UV0에서 R(X)은 시작 진행률, G(Y)는 유지 구간이다.
INK = (.046, .002, .006)
RED = (.46, .012, .018)
IVORY = (1., .81, .50)
EDGE = (1., .97, .83)
PROFILE = ((-1., INK), (-.70, RED), (.06, RED), (.28, IVORY), (.67, EDGE), (1., INK))


def ribbon(steps, section, profile=PROFILE):
    # 각 단면을 가로지르는 띠다. 양면 재질이라 테두리를 막지 않는다.
    for index in range(steps + 1):
        t = index / steps
        start = len(vertices)
        for side, color in profile:
            x_cm, y_cm, z_cm, phase, span = section(t, side)
            # FBX Y-forward, Z-up → UE +X 전방, +Y 오른쪽. V는 임포트 때 뒤집힌다.
            vertices.append((x_cm * .01, -y_cm * .01, z_cm * .01))
            colors.append((*color, 1.))
            phases.append((phase, 1. - span))
        if index:
            for i in range(start, start + len(profile) - 1):
                prev = i - len(profile)
                faces.extend(((prev, i, i + 1), (prev, i + 1, prev + 1)))


def bite():
    # 게임 시점에서도 양쪽 턱이 보이도록, 입 앞에서 높이와 전후 간격을 함께 좁힌다.
    # 흰 바닥 위에서도 양쪽 턱과 이빨이 이어져 보이도록 어두운 적색 테두리를 남긴다.
    crimson = (.24, .003, .012)
    gum = ((-1., INK), (-.76, crimson), (-.12, RED), (.31, IVORY), (.56, crimson), (1., INK))
    enamel = ((-1., INK), (-.82, crimson), (-.52, RED), (-.21, IVORY), (.31, EDGE), (.60, crimson), (1., INK))

    def jaw_gap_cm(y_cm):
        return 44. - 22. * (y_cm / 67.) ** 2

    for jaw in (1, -1):
        def rim(t, side):
            y_cm = (t - .5) * 134.
            gap_cm = jaw_gap_cm(y_cm) + side * (1. + 7. * sin(pi * t))
            return 90. + jaw * gap_cm, y_cm, 109. + jaw * gap_cm * .28, abs(t - .5) * .12, .62

        ribbon(32, rim, gum)
        # 위아래의 긴 송곳니 사이에 짧은 앞니가 엇물린다.
        teeth_cm = (-48, -16, 16, 48) if jaw > 0 else (-32, 0, 32)
        for root_cm in teeth_cm:
            def fang(t, side):
                base_cm = jaw_gap_cm(root_cm)
                tip_cm = -10. if abs(root_cm) > 25 else -3.
                gap_cm = base_cm * (1. - t) + tip_cm * t
                half_width_cm = (15. if abs(root_cm) > 25 else 13.) * (1. - t ** 1.35) + .15
                y_cm = root_cm * (1. - .13 * t ** 2) + side * half_width_cm
                return 90. + jaw * gap_cm, y_cm, 110. + jaw * gap_cm * .28, .26 * t, .68

            ribbon(8, fang, enamel)


def claw():
    # 몸 왼쪽(-Y)부터 오른쪽으로. 바깥 발톱의 중앙 단면 끝이 원본 반지름이다.
    for index, radius_cm in enumerate((200., 165., 131.)):
        def stroke(t, side):
            angle = radians(-60. + 120. * t)
            envelope = sin(pi * t) ** .7
            width_cm = .6 + (21. - 2. * index) * envelope
            r_cm = radius_cm - .5 * (1. - side) * width_cm - 12. * (2. * t - 1.) ** 2
            height_cm = 82. - 38. * t + 6. * envelope - index * 3.
            phase = .60 * t + .035 * index + .036 * (1. - side)
            return r_cm * cos(angle), r_cm * sin(angle), height_cm, phase, .39 - .12 * t

        ribbon(56, stroke)


def export(name, output):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(vertices, [], faces)
    mesh.update()
    assert not mesh.validate() and 0 < len(mesh.polygons) <= 2000
    assert all(face.area > 0 for face in mesh.polygons)
    assert len(set(vertices)) == len(vertices) == len({i for face in faces for i in face})
    obj = bpy.data.objects.new(name, mesh)
    collection.objects.link(obj)
    tint = mesh.color_attributes.new(name='Tint', type='BYTE_COLOR', domain='POINT')
    uv = mesh.uv_layers.new(name='PhaseMap')
    for i, color in enumerate(colors):
        tint.data[i].color = color
    for loop in mesh.loops:
        uv.data[loop.index].uv = phases[loop.vertex_index]
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    result = bpy.ops.export_scene.fbx(filepath=str(output / (name + '.fbx')), use_selection=True, axis_forward='Y', axis_up='Z',
                                      mesh_smooth_type='FACE', colors_type='LINEAR', use_mesh_modifiers=False, bake_anim=False)
    assert 'FINISHED' in result
    print(name, len(faces), 'triangles')


if __name__ == '__main__':
    if not bpy.app.background:
        raise RuntimeError('별도 백그라운드 프로세스에서 실행하세요.')
    output = Path(sys.argv[sys.argv.index('--') + 1]) if '--' in sys.argv else Path(__file__).resolve().parent
    output.mkdir(parents=True, exist_ok=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    collection = bpy.data.collections.new('COL_MonsterAttack')
    bpy.context.scene.collection.children.link(collection)
    for name, build in (('SM_Bite', bite), ('SM_Claw', claw)):
        vertices, colors, phases, faces = [], [], [], []
        build()
        export(name, output)
