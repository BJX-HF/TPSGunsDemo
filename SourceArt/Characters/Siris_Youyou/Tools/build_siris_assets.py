"""Maintain the imported Siris assets without replacing the shared Lyra pawn."""
from pathlib import Path
import unreal

tools=Path(unreal.Paths.project_dir())/'SourceArt/Characters/Siris_Youyou/Tools'
for name in ['fix_siris_retarget_setup.py','restore_lyra_siris_runtime.py','repair_siris_materials.py','validate_siris_fix.py']:
    script=tools/name
    exec(compile(script.read_text(encoding='utf-8'),str(script),'exec'),{})
