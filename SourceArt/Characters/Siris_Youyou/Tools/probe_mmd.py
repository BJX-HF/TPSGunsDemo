import sys
sys.path.insert(0, r'SourceArt\Characters\Siris_Youyou\Tools\opencc')
sys.path.insert(0, r'SourceArt\Characters\Siris_Youyou\Tools\blender_mmd_tools-main')
import bpy
try:
    bpy.ops.preferences.addon_enable(module='mmd_tools')
except Exception as e:
    print('enable error', repr(e))
print('ops', [x for x in dir(bpy.ops.mmd_tools) if 'import' in x])
