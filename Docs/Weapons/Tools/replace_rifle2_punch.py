import unreal

asset = unreal.load_asset('/Game/Audio/Sounds/Weapons/Rifle2/MSS_Weapons_Rifle2_Fire')
new_wave = unreal.load_asset('/Game/Audio/SoundWaves/Weapons/AK47_COD_MW2019')
assert asset and new_wave
editor = unreal.get_default_object(unreal.MetaSoundEditorSubsystem)
builder, result = editor.find_or_begin_building(asset)
assert result == unreal.MetaSoundBuilderResult.SUCCEEDED, result
literal = unreal.MetasoundFrontendLiteralBlueprintAccess.create_meta_sound_literal_from_object_array([new_wave])
set_result = builder.set_graph_input_default('Punch-Close', literal)
assert set_result == unreal.MetaSoundBuilderResult.SUCCEEDED, set_result
backup = 'D:/TPSGunsDemo/TPSGunsDemo/Saved/MSS_Weapons_Rifle2_Fire.backup.uasset'
unreal.EditorAssetLibrary.save_asset('/Game/Audio/Sounds/Weapons/Rifle2/MSS_Weapons_Rifle2_Fire', only_if_is_dirty=False)
unreal.EditorAssetLibrary.delete_asset('/Game/Audio/Sounds/Weapons/Rifle2/MSS_Weapons_Rifle2_Fire')
_, build_result = editor.build_to_asset(builder, 'Codex', 'MSS_Weapons_Rifle2_Fire', '/Game/Audio/Sounds/Weapons/Rifle2')
assert build_result == unreal.MetaSoundBuilderResult.SUCCEEDED, build_result
unreal.EditorAssetLibrary.save_asset('/Game/Audio/Sounds/Weapons/Rifle2/MSS_Weapons_Rifle2_Fire', only_if_is_dirty=False)
unreal.log('AK47_MW2019_METASOUND_REPLACED')
