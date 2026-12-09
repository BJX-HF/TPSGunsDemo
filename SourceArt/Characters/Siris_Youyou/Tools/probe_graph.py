import unreal
abp=unreal.load_object(None,'/Game/Characters/Siris_Youyou/Animations/ABP_Siris_Youyou')
print('graphs',abp.get_animation_graphs())
for g in abp.get_animation_graphs(): print(type(g),[x for x in dir(g) if not x.startswith('_')])
