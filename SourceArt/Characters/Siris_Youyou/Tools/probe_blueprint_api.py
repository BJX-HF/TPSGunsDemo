import unreal
from pathlib import Path
names=[x for x in dir(unreal.BlueprintEditorLibrary) if not x.startswith('_')]
Path(r'D:\\TPSGunsDemo\\TPSGunsDemo\\Saved\\BlueprintEditorLibraryApi.txt').write_text('\n'.join(names),encoding='utf-8')
print('BP_API_DONE')
