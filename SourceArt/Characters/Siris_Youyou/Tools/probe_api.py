import unreal
from pathlib import Path
names=[x for x in dir(unreal) if any(k in x.lower() for k in ['retarget','ikrig','rigcontroller','animblueprintfactory','physicsassetfactory'])]
Path(r'D:\TPSGunsDemo\TPSGunsDemo\Saved\SirisApiProbe.txt').write_text('\n'.join(names),encoding='utf-8')
print('API_PROBE_DONE',len(names))
