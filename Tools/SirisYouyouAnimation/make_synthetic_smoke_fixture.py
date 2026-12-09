"""Generate a one-bone, two-frame synthetic fixture; these are NOT Snowbreak game assets."""
from pathlib import Path
import struct

out = Path(__file__).resolve().parent / 'synthetic-smoke'
out.mkdir(exist_ok=True)

def chunk(name, size=0, count=0, data=b''):
    return struct.pack('<20siii', name.encode('ascii'), 1999801, size, count) + data

bone = struct.pack('<64siii4f3f4f', b'root', 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1, 1, 1, 1)
points = b''.join(struct.pack('<3f', *point) for point in ((0, 0, 0), (100, 0, 0), (0, 100, 0)))
wedges = b''.join(struct.pack('<HHffBBH', index, 0, u, v, 0, 0, 0) for index, u, v in ((0, 0, 0), (1, 1, 0), (2, 0, 1)))
face = struct.pack('<HHHBBI', 0, 1, 2, 0, 0, 1)
material = struct.pack('<64s6i', b'SyntheticMaterial', 0, 0, 0, 0, 0, 0)
weights = b''.join(struct.pack('<fii', 1, point, 0) for point in range(3))
psk = chunk('ACTRHEAD') + chunk('PNTS0000', 12, 3, points) + chunk('VTXW0000', 16, 3, wedges)
psk += chunk('FACE0000', 12, 1, face) + chunk('MATT0000', 88, 1, material)
psk += chunk('REFSKELT', 120, 1, bone) + chunk('RAWWEIGHTS', 12, 3, weights)
(out / 'SyntheticTriangle.psk').write_bytes(psk)
info = struct.pack('<64s64s4i3f3i', b'SyntheticTranslate', b'None', 1, 0, 0, 2, 0, 2, 30, 0, 0, 2)
keys = b''.join(struct.pack('<3f4ff', x, 0, 0, 0, 0, 0, 1, 1 / 30) for x in (0, 10))
psa = chunk('ANIMHEAD') + chunk('BONENAMES', 120, 1, bone) + chunk('ANIMINFO', 168, 1, info) + chunk('ANIMKEYS', 32, 2, keys)
(out / 'SyntheticTranslate.psa').write_bytes(psa)
print(out)

# Matching UEFormat v10 fixtures explicitly include a scale track (1 -> 2).
def text(value):
    encoded = value.encode('utf-8')
    return struct.pack('<i', len(encoded)) + encoded

def array(records):
    return struct.pack('<i', len(records)) + b''.join(records)

def attrs(**attributes):
    return struct.pack('<i', len(attributes)) + b''.join(text(name) + struct.pack('<i', len(data)) + data for name, data in attributes.items())

def ueformat(kind, name, body):
    return b'UEFORMAT' + text(kind) + bytes([10]) + text(name) + text('/Synthetic/' + name) + b'\0' + body

ue_bone = text('root') + struct.pack('<i3f4f3f', -1, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1)
lod = text('LOD0') + attrs(VERTICES=struct.pack('<i', 3) + points,
    INDICES=struct.pack('<i3i', 3, 0, 1, 2),
    WEIGHTS=array([struct.pack('<Hif', 0, index, 1) for index in range(3)]))
model = attrs(LODS=array([lod]), SKELETON=attrs(BONES=array([ue_bone])))
(out / 'SyntheticTriangle.uemodel').write_bytes(ueformat('UEMODEL', 'SyntheticTriangle', model))
track = text('root') + array([struct.pack('<i3f', frame, x, 0, 0) for frame, x in ((0, 0), (1, 10))])
track += array([struct.pack('<i4f', frame, 0, 0, 0, 1) for frame in (0, 1)])
track += array([struct.pack('<i3f', frame, value, value, value) for frame, value in ((0, 1), (1, 2))])
metadata = struct.pack('<if', 2, 30) + text('') + struct.pack('<BBi', 0, 0, 0)
animation = attrs(METADATA=metadata, TRACKS=array([track]))
(out / 'SyntheticTranslateScale.ueanim').write_bytes(ueformat('UEANIM', 'SyntheticTranslateScale', animation))
