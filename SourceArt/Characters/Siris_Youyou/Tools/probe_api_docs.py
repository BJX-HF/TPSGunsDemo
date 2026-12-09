import unreal
from pathlib import Path
names=['apply_auto_generated_retarget_definition','create_new_ik_rig_asset','run_batch_retarget','duplicate_and_retarget','auto_map_chains','set_source_chain','set_retarget_chain_start_bone']
lines=[]
for clsname in ['IKRigController','IKRigDefinitionFactory','IKRetargetBatchOperation','IKRetargeterController']:
 c=getattr(unreal,clsname)
 for n in names:
  if hasattr(c,n):
   fn=getattr(c,n); lines.append(clsname+'.'+n+' doc='+str(fn.__doc__))
Path(r'D:\TPSGunsDemo\TPSGunsDemo\Saved\SirisApiDocs.txt').write_text('\n'.join(lines),encoding='utf-8')
print('API_DOC_DONE')
