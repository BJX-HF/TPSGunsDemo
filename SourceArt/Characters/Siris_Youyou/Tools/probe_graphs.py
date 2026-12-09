import unreal
for n in ['BlueprintEditorLibrary','AnimationLibrary','AnimGraphLibrary','AnimGraphNode_SequencePlayer','AnimGraphNode_Root']:
 c=getattr(unreal,n); print('CLASS',n); print([x for x in dir(c) if not x.startswith('_')])
for path in ['/Game/Characters/Siris_Youyou/Animations/ABP_Siris_Youyou','/Game/Characters/Heroes/Mannequin/Animations/ABP_Mannequin_Base']:
 bp=unreal.load_object(None,path); print('BP',path)
 for g in bp.get_animation_graphs():
  print('GRAPH',g, [x for x in dir(g) if not x.startswith('_')]);
  try: print('PROPS',g.get_editor_property('nodes'))
  except Exception as e: print('NERR',e)
