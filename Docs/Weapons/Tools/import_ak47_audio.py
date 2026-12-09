import unreal
from pathlib import Path

root = Path(unreal.Paths.project_dir()).resolve()
source = root / 'SourceArt/Audio/AK47_COD_MW2019.wav'
assert source.exists(), source

task = unreal.AssetImportTask()
task.set_editor_properties({
    'filename': str(source),
    'destination_path': '/Game/Audio/SoundWaves/Weapons',
    'destination_name': 'AK47_COD_MW2019',
    'automated': True,
    'save': True,
    'replace_existing': True,
})
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
asset = unreal.load_asset('/Game/Audio/SoundWaves/Weapons/AK47_COD_MW2019')
assert asset, 'Audio import failed'
assert unreal.EditorAssetLibrary.save_loaded_asset(asset, False)
unreal.log('AK47_COD_AUDIO_IMPORT_SUCCESS')
