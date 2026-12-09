"""Opt only the Siris cosmetic into its smaller weapon attachment driver."""
import unreal
part=unreal.load_asset('/Game/Characters/Siris_Youyou/Blueprints/B_Siris_CharacterPart')
cdo=unreal.get_default_object(part.generated_class())
tags=list(cdo.get_editor_property('tags'))
if 'SirisWeaponFit' not in [str(t) for t in tags]: tags.append('SirisWeaponFit')
cdo.set_editor_property('tags',tags)
unreal.BlueprintEditorLibrary.compile_blueprint(part)
assert 'BS_UP_TO_DATE' in str(part.status)
unreal.EditorAssetLibrary.save_loaded_asset(part,False)
print('SIRIS_WEAPON_FIT_CONFIGURED')
