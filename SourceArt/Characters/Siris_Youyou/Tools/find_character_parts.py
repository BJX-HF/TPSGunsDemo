import unreal
from pathlib import Path

lines = []
paths = unreal.EditorAssetLibrary.list_assets('/ShooterCore', True, False) + unreal.EditorAssetLibrary.list_assets('/Game', True, False)
seen = set()
for path in paths:
    if path in seen:
        continue
    seen.add(path)
    if any(term.lower() in path.lower() for term in ['characterpart', 'mannequin', 'cosmetic', 'hero']):
        try:
            obj = unreal.load_object(None, path)
            cls = obj.get_class().get_name() if obj else 'None'
            lines.append(f'{path} CLASS={cls}')
            if obj and any(term in cls.lower() for term in ['characterpart', 'cosmetic', 'pawn']):
                for prop in ['mesh', 'actor_class', 'part_type', 'character_part', 'part', 'additional_meshes', 'default_mesh']:
                    try:
                        value = obj.get_editor_property(prop)
                        if value is not None and str(value) not in ('None', '', '[]'):
                            lines.append(f'  {prop}={value}')
                    except Exception:
                        pass
        except Exception as exc:
            lines.append(f'{path} ERR={exc!r}')
Path(r'D:\\TPSGunsDemo\\TPSGunsDemo\\Saved\\CharacterPartsSearch.txt').write_text('\n'.join(lines), encoding='utf-8')
print('CHARACTER_PARTS_SEARCH_WRITTEN', len(lines))
