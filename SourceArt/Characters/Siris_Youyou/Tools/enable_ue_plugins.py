from pathlib import Path
p=Path('TPSGunsDemo.uproject')
s=p.read_text(encoding='utf-8-sig')
marker='\t\t{\n\t\t\t"Name": "AssetQuickOpen"'
insert='''\t\t{\n\t\t\t"Name": "PythonScriptPlugin",\n\t\t\t"Enabled": true,\n\t\t\t"TargetAllowList": [\n\t\t\t\t"Editor"\n\t\t\t]\n\t\t},\n\t\t{\n\t\t\t"Name": "EditorScriptingUtilities",\n\t\t\t"Enabled": true,\n\t\t\t"TargetAllowList": [\n\t\t\t\t"Editor"\n\t\t\t]\n\t\t},\n\t\t{\n\t\t\t"Name": "IKRig",\n\t\t\t"Enabled": true,\n\t\t\t"TargetAllowList": [\n\t\t\t\t"Editor"\n\t\t\t]\n\t\t},\n'''
if '"Name": "PythonScriptPlugin"' not in s:
    if marker not in s: raise SystemExit('marker missing')
    s=s.replace(marker, insert+marker, 1)
p.write_text(s, encoding='utf-8')
