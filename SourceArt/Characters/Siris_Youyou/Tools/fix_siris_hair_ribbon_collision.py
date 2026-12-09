import unreal
from pathlib import Path

ASSET_PATH = '/Game/Characters/Siris_Youyou/Animations/ABP_Siris_Youyou'
REPORT_PATH = Path(r'D:\TPSGunsDemo\TPSGunsDemo\Saved\SirisHairRibbonCollisionFix.txt')

HEAD_ROOTS = ('hf_', 'yhb', 'yzb', 'yb_', 'zhb', 'zzb', 'zb_', 'yts', 'zts', 'e_')
TORSO_ROOTS = ('bd_', 'wt_')
LOWER_ROOTS = ('yyd', 'zyd')

def make_limit(bone_name, radius):
    limit = unreal.AnimPhysSphericalLimit()
    driving_bone = limit.get_editor_property('driving_bone')
    driving_bone.set_editor_property('bone_name', bone_name)
    limit.set_editor_property('driving_bone', driving_bone)
    limit.set_editor_property('sphere_local_offset', unreal.Vector(0.0, 0.0, 0.0))
    limit.set_editor_property('limit_radius', radius)
    limit.set_editor_property('limit_type', unreal.SphericalLimitType.OUTER)
    return limit

bp = unreal.load_object(None, ASSET_PATH)
if not bp:
    raise RuntimeError(f'Animation blueprint not found: {ASSET_PATH}')

graphs = bp.get_animation_graphs()
if not graphs:
    raise RuntimeError('Siris animation graph is missing')

dynamics_nodes = graphs[0].get_graph_nodes_of_class(unreal.AnimGraphNode_AnimDynamics)
changed = []
for node in dynamics_nodes:
    settings = node.get_editor_property('node')
    bound_bone = settings.get_editor_property('bound_bone').get_editor_property('bone_name')
    root = str(bound_bone)
    if root.startswith(HEAD_ROOTS):
        limits = [make_limit('頭', 8.0), make_limit('上半身2', 18.0)]
    elif root.startswith(TORSO_ROOTS):
        limits = [make_limit('上半身2', 19.0)]
    elif root.startswith(LOWER_ROOTS):
        limits = [make_limit('下半身', 15.0)]
    else:
        continue
    settings.set_editor_property('spherical_limits', limits)
    settings.set_editor_property('use_spherical_limits', True)
    settings.set_editor_property('override_linear_damping', True)
    settings.set_editor_property('linear_damping_override', 0.85)
    settings.set_editor_property('override_angular_damping', True)
    settings.set_editor_property('angular_damping_override', 0.85)
    node.set_editor_property('node', settings)
    changed.append(f'{root}: ' + ', '.join(f'{limit.get_editor_property("driving_bone").get_editor_property("bone_name")} outer {limit.get_editor_property("limit_radius"):.1f}cm' for limit in limits))

if len(changed) != len(dynamics_nodes):
    raise RuntimeError(f'Unexpected dynamics node count: changed={len(changed)} total={len(dynamics_nodes)}')

bp.modify()
unreal.BlueprintEditorLibrary.compile_blueprint(bp)
if not unreal.EditorAssetLibrary.save_asset(ASSET_PATH):
    raise RuntimeError('Failed to save Siris animation blueprint')

REPORT_PATH.write_text(
    'PASS Siris hair/ribbon body limits applied\n'
    + f'Nodes={len(changed)}\n'
    + '\n'.join(changed) + '\n',
    encoding='utf-8',
)
print(f'SIRIS_HAIR_RIBBON_COLLISION_FIXED nodes={len(changed)}')
