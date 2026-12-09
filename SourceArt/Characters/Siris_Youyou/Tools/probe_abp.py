import unreal
abp=unreal.load_object(None,'/Game/Characters/Siris_Youyou/Animations/ABP_Siris_Youyou')
for p in ['target_skeleton','skeleton','preview_skeletal_mesh']:
 try: print(p,abp.get_editor_property(p))
 except Exception as e: print(p,e)
