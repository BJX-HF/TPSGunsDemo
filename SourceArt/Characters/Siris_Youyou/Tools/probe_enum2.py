import unreal
for c in [unreal.RetargetSourceOrTarget,unreal.AutoMapChainType]:
 print(c,dir(c));
 for n in dir(c):
  if n.isupper():
   try: print(n,getattr(c,n))
   except: pass
