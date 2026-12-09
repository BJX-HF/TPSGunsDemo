import unreal
from pathlib import Path
lines=[]
bp=unreal.load_object(None,'/ShooterCore/Game/B_Hero_ShooterMannequin')
lines.append('BP class '+str(bp.get_class()))
try:
 gc=bp.generated_class(); lines.append('gen '+str(gc)); cdo=unreal.get_default_object(gc); lines.append('cdo '+str(cdo)+' class='+str(cdo.get_class()))
 for comp in cdo.get_components_by_class(unreal.SkeletalMeshComponent):
  lines.append('COMP '+str(comp)+' name='+comp.get_name())
  try: lines.append(' mesh='+str(comp.get_editor_property('skeletal_mesh')))
  except Exception as e: lines.append(' mesherr '+repr(e))
  try: lines.append(' anim='+str(comp.get_editor_property('anim_class')))
  except Exception as e: lines.append(' animerr '+repr(e))
except Exception as e: lines.append('ERR '+repr(e))
lines.append('PhysicsFactory dir '+str([x for x in dir(unreal.PhysicsAssetFactory) if not x.startswith('_')]))
lines.append('AssetTools dir '+str([x for x in dir(unreal.AssetToolsHelpers.get_asset_tools()) if 'asset' in x.lower() or 'import' in x.lower()]))
Path(r'D:\TPSGunsDemo\TPSGunsDemo\Saved\SirisBPProbe.txt').write_text('\n'.join(lines),encoding='utf-8')
print('BP_PROBE_DONE')
