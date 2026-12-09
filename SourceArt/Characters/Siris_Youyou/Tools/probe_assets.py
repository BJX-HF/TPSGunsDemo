import unreal
from pathlib import Path
out=Path(r'D:\\TPSGunsDemo\\TPSGunsDemo\\Saved\\SirisProbe.txt')
lines=[]
paths=['/Game/Characters/Heroes/Mannequin','/Game/Characters','/ShooterCore/Game']
for p in paths:
    lines.append('PATH '+p)
    try:
        for a in unreal.EditorAssetLibrary.list_assets(p,recursive=True,include_folder=False):
            if any(k in a.lower() for k in ['mannequin','hero','rifle','fire','reload','shooter']): lines.append(a)
    except Exception as e: lines.append('ERR '+repr(e))
for objpath in ['/Game/Characters/Heroes/Mannequin/SK_Mannequin','/Game/Characters/Heroes/Mannequin/ABP_Mannequin','/ShooterCore/Game/B_Hero_ShooterMannequin','/ShooterCore/Game/HeroData_ShooterGame']:
    o=unreal.load_object(None,objpath)
    lines.append('OBJ '+objpath+' -> '+str(o)+' class='+str(o.get_class().get_name()) if o else 'OBJ '+objpath+' -> None')
    if o:
        try: lines.append('  props '+str(o.get_editor_property_names()))
        except Exception as e: lines.append(' propserr '+repr(e))
out.write_text('\n'.join(lines),encoding='utf-8')
print('PROBE_WRITTEN',str(out))
