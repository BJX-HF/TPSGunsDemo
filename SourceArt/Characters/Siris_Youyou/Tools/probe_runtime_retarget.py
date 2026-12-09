import unreal
from pathlib import Path
lines=[]
for p in ['/Game/Characters/Siris_Youyou/Animations/ABP_Siris_Youyou','/Game/Characters/Cosmetics/B_CharacterSelection','/Game/Characters/Cosmetics/B_PickRandomCharacter']:
    bp=unreal.load_asset(p)
    for graph in unreal.BlueprintEditorLibrary.list_graphs(bp):
        editor=unreal.BlueprintGraphEditor.get_graph_editor(graph)
        lines.append('GRAPH '+p+' '+graph.get_name())
        for node in editor.list_all_nodes():
            lines.append('NODE '+node.get_name()+' '+str(node.get_node_title()))
            lines.append('NODE_API '+str([x for x in dir(node) if 'pin' in x]))
        if graph.get_name()=='AnimGraph':
            available=editor.list_available_nodes([])
            lines.append('AVAILABLE '+str([str(x) for x in available if 'retarget' in str(x).lower()]))
for cls in [unreal.BlueprintGraphPin,unreal.SubobjectDataSubsystem,unreal.AnimGraphNode_RetargetPoseFromMesh]:
    lines.append(cls.__name__+' DIR '+str([x for x in dir(cls) if not x.startswith('_')]))
Path(unreal.Paths.project_saved_dir(),'SirisRetargetProbe.txt').write_text('\n'.join(lines),encoding='utf-8')
