import unreal
from pathlib import Path
out=Path(r'D:\\TPSGunsDemo\\TPSGunsDemo\\Saved\\ExperienceBlueprintInspection.txt')
lines=[]
def p(x): lines.append(str(x))

for path in ['/ShooterCore/Experiences/B_ShooterGame_Perf','/ShooterCore/Weapons/B_WeaponInstance_Base']:
    bp=unreal.load_object(None,path); p(f'BP {path} {bp}')
    if not bp: continue
    p('DIR '+str([x for x in dir(bp) if any(k in x.lower() for k in ['graph','compile','generated','property','parent'])]))
    try:
        gc=bp.generated_class(); p(f'GENCLASS {gc}')
        cdo=unreal.get_default_object(gc); p(f'CDO {cdo}')
        for prop in ['default_pawn_data','pawn_class','ubergraph_pages','function_graphs','graphs','parent_class']:
            try: p(f'PROP {prop} = {cdo.get_editor_property(prop)}')
            except Exception as e: p(f'PROP {prop} ERR {e!r}')
        for prop in ['ubergraph_pages','function_graphs','graphs']:
            try:
                arr=bp.get_editor_property(prop); p(f'BP_PROP {prop} len={len(arr)}')
                for g in arr: p(f' GRAPH {g} nodes={len(g.get_nodes())}')
            except Exception as e: p(f'BP_PROP {prop} ERR {e!r}')
    except Exception as e:p(f'GEN_ERROR {e!r}')

out.write_text('\n'.join(lines),encoding='utf-8'); print('EXPERIENCE_BP_INSPECTION_WRITTEN')
