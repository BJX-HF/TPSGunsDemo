import unreal
from pathlib import Path

REPORT = Path(r'D:\\TPSGunsDemo\\TPSGunsDemo\\Saved\\SirisAssetValidation.txt')
lines = []

def line(s):
    lines.append(str(s))

paths = [
    '/Game/Characters/Siris_Youyou/Mesh/SK_Siris_Youyou',
    '/Game/Characters/Siris_Youyou/Mesh/SK_Siris_Youyou_Skeleton',
    '/Game/Characters/Siris_Youyou/Mesh/SK_Siris_Youyou_PhysicsAsset',
    '/Game/Characters/Siris_Youyou/Animations/ABP_Siris_Youyou',
    '/Game/Characters/Siris_Youyou/Blueprints/BP_Siris_Youyou',
    '/Game/Characters/Siris_Youyou/Rig/IKR_Siris_Youyou',
    '/Game/Characters/Siris_Youyou/Animations/RTG_Siris_Youyou',
    '/ShooterCore/Game/HeroData_ShooterGame',
]

for path in paths:
    obj = unreal.load_object(None, path)
    line(f'{path} | loaded={bool(obj)} | class={obj.get_class().get_name() if obj else "None"}')

bp = unreal.load_object(None, '/Game/Characters/Siris_Youyou/Blueprints/BP_Siris_Youyou')
if bp:
    cdo = unreal.get_default_object(bp.generated_class())
    meshes = cdo.get_components_by_class(unreal.SkeletalMeshComponent)
    for comp in meshes:
        if comp.get_name() == 'CharacterMesh0':
            mesh = comp.get_editor_property('skeletal_mesh')
            anim = comp.get_editor_property('anim_class')
            line(f'CharacterMesh0 mesh={mesh.get_path_name() if mesh else None}')
            line(f'CharacterMesh0 anim_class={anim.get_path_name() if anim else None}')

hero = unreal.load_object(None, '/ShooterCore/Game/HeroData_ShooterGame')
if hero:
    try:
        pawn = hero.get_editor_property('pawn_class')
        line(f'HeroData pawn_class={pawn.get_path_name() if pawn else None}')
    except Exception as e:
        line(f'HeroData pawn_class ERROR {e!r}')

retarget_dir = '/Game/Characters/Siris_Youyou/Animations/Retargeted'
assets = unreal.EditorAssetLibrary.list_assets(retarget_dir, recursive=False, include_folder=False)
line(f'Retargeted count={len(assets)}')
for p in sorted(assets):
    line(p)

REPORT.write_text('\n'.join(lines), encoding='utf-8')
print('SIRIS_VALIDATION_WRITTEN', str(REPORT))
