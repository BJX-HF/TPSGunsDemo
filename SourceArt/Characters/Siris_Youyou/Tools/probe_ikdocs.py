import unreal
for cls,names in [('IKRigController',['add_solver','add_retarget_chain']),('IKRigFullBodyIKSolver',['__init__']),('IKRigLimbSolver',['__init__'])]:
 c=getattr(unreal,cls)
 print(cls)
 for n in names:
  if hasattr(c,n): print(n,getattr(c,n).__doc__)
