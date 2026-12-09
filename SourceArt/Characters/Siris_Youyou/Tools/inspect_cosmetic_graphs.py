import unreal
from pathlib import Path

paths=['/Game/Characters/Cosmetics/B_CharacterSelection','/Game/Characters/Cosmetics/B_MannequinPawnCosmetics','/Game/Characters/Cosmetics/B_Manny']
lines=[]
for path in paths:
    bp=unreal.load_object(None,path)
    lines.append(f'BP {path} {bp}')
    if not bp: continue
    try: graphs=unreal.BlueprintEditorLibrary.list_graphs(bp)
    except Exception as exc:
        lines.append(f'GRAPHS_ERR {exc!r}'); continue
    lines.append(f'GRAPHS {len(graphs)}')
    for graph in graphs:
        lines.append(f'GRAPH {graph.get_name()}')
        try: objs=unreal.get_objects_with_outer(graph,True)
        except Exception as exc: lines.append(f'OUTER_ERR {exc!r}'); continue
        for node in objs:
            try: title=unreal.BlueprintEditorLibrary.get_node_title(node)
            except: title='?'
            lines.append(f' NODE {node.get_class().get_name()} {title} name={node.get_name()}')
            try:
                for pin in node.pins:
                    if pin.direction == unreal.EEdGraphPinDirection.EGPD_Input:
                        lines.append(f'  PIN {pin.pin_name} default={pin.default_value!r}')
            except: pass
Path(r'D:\\TPSGunsDemo\\TPSGunsDemo\\Saved\\CosmeticGraphInspection.txt').write_text('\n'.join(lines),encoding='utf-8')
print('COSMETIC_GRAPH_INSPECTION_WRITTEN')
