import unreal
print(unreal.RetargetSourceOrTarget.__dict__ if hasattr(unreal.RetargetSourceOrTarget,'__dict__') else dir(unreal.RetargetSourceOrTarget))
print([x for x in dir(unreal) if x.startswith('AutoMapChain')])
