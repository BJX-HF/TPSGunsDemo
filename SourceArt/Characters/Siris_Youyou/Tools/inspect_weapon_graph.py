import unreal
from pathlib import Path
out=Path(r'D:\\TPSGunsDemo\\TPSGunsDemo\\Saved\\WeaponGraphInspection.txt')
lines=[]
def p(x): lines.append(str(x))
bp=unreal.load_object(None,'/ShooterCore/Weapons/B_WeaponInstance_Base')
p(f'BP {bp}')
graphs=unreal.BlueprintEditorLibrary.list_graphs(bp)
p(f'GRAPHS {len(graphs)}')
for g in graphs:
    p('GRAPH_DIR '+str([x for x in dir(g) if any(k in x.lower() for k in ['node','graph','schema'])]))
    nodes=[]
    try: nodes=unreal.get_objects_with_outer(g, True)
    except Exception as e: p('OUTER_ERROR '+repr(e))
    if not nodes:
        p('NO_NODE_API')
        continue
    p(f'GRAPH {g.get_name()} nodes={len(nodes)}')
    for n in nodes:
        try:title=unreal.BlueprintEditorLibrary.get_node_title(n)
        except:title='?'
        p(f'NODE {n.get_name()} class={n.get_class().get_name()} title={title}')
        try:
            for pin in n.pins:
                links=[f'{x.node.get_name()}.{x.pin_name}' for x in pin.linked_to]
                p(f' PIN {pin.pin_name} dir={pin.direction} type={pin.pin_type} default={pin.default_value!r} links={links}')
        except Exception as e:p(f' PIN_ERROR {e!r}')
out.write_text('\n'.join(lines),encoding='utf-8'); print('WEAPON_GRAPH_INSPECTION_WRITTEN')
