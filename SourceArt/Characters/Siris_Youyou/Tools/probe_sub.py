import unreal
from pathlib import Path
c=unreal.SkeletalMeshEditorSubsystem
lines=['DIR '+str([x for x in dir(c) if not x.startswith('_')])]
s=unreal.get_editor_subsystem(c)
lines.append('SUB '+str(s))
lines.append('SUBDIR '+str([x for x in dir(s) if not x.startswith('_')]))
Path(r'D:\TPSGunsDemo\TPSGunsDemo\Saved\SirisSubProbe.txt').write_text('\n'.join(lines),encoding='utf-8')
print('SUB_PROBE_DONE')
