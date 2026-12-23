#!/usr/bin/env python3
"""Files of other programs through the importer: python3 tests/import/check.py build/shot
The .blend files were saved by Blender 3.6 (packed with gzip) and 5.3, the .fbx by Blender, the package holds what Unity writes for a small scene."""
import json, os, random, struct, subprocess, sys, tempfile

shot = os.path.abspath(sys.argv[1])
here = os.path.dirname(os.path.abspath(__file__))
env = dict(os.environ, VXE_BLENDER='no')
bad = []


def check(name, ok, seen=''):
    print(('ok   ' if ok else 'FAIL ') + name + ('' if ok else f'  {seen}'))
    if not ok: bad.append(name)


def glb(path):
    d = open(path, 'rb').read()
    n = struct.unpack_from('<I', d, 12)[0]
    return json.loads(d[20:20 + n])


def convert(name, folder):
    out = os.path.join(folder, name + '.glb')
    r = subprocess.run([shot, '--convert', os.path.join(here, name), out], env=env, capture_output=True, text=True, timeout=300)
    return (glb(out) if r.returncode == 0 else None), r.stdout + r.stderr


def triangles(g): return sum(g['accessors'][p['indices']]['count'] // 3 for m in g['meshes'] for p in m['primitives'])


with tempfile.TemporaryDirectory() as t:
    for f in ('blender5.blend', 'blender3.blend'):
        g, log = convert(f, t)
        check(f, g is not None, log)
        if not g: continue
        check(f + ' triangles', triangles(g) == 12 + 960 + 968, triangles(g))
        m = {x['name']: x for x in g['materials']}
        check(f + ' materials', set(m) == {'Red', 'Checks', 'Gold', 'Glow'} and m['Gold']['pbrMetallicRoughness']['metallicFactor'] == 1 and 'baseColorTexture' in m['Checks']['pbrMetallicRoughness'], list(m))
        check(f + ' light of its own', m['Glow']['extensions']['KHR_materials_emissive_strength']['emissiveStrength'] == 3)
        n = {x['name']: x for x in g['nodes']}
        ball = n['Ball']['translation']
        check(f + ' places', abs(ball[0] - 2.63) < .01 and abs(ball[2] - 1.44) < .01 and g['nodes'].index(n['Ball']) in n['Box']['children'], ball)
        check(f + ' says what is missing', 'Bevel' in log, log)
    g, log = convert('bones.fbx', t)
    check('bones.fbx', g is not None and len(g['skins'][0]['joints']) == 2 and [a['name'] for a in g['animations']] == ['Bend'], log)
    g, log = convert('quad.ply', t)
    check('quad.ply', g is not None and triangles(g) == 2, log)
    g, log = convert('one.stl', t)
    check('one.stl', g is not None and triangles(g) == 1, log)

    p = os.path.join(t, 'game.vxp')
    r = subprocess.run([shot, '--unity', os.path.join(here, 'level.unitypackage'), p], env=env, capture_output=True, text=True, timeout=300)
    check('level.unitypackage', r.returncode == 0, r.stderr)
    if r.returncode == 0:
        e = {x['name']: x for x in json.load(open(p, encoding='utf-8'))['scenes']['Level']['entities']}
        check('scene of Unity', set(e) == {'Floor', 'Ball', 'Tower left', 'one'}, list(e))
        check('places are mirrored', e['Tower left']['pos'] == [3, 0, 0] and e['Tower left']['rot'] == [0, -90, 0], e['Tower left'])
        check('bodies', e['Ball']['body'] == 'dynamic' and e['Floor']['body'] == 'static')
        files = os.listdir(os.path.join(t, 'models', 'level'))
        check('a picture once for all models', files.count('wood.png') == 1 and 'Tower.glb' in files, files)
        g = glb(os.path.join(t, 'models', 'level', 'Tower.glb'))
        check('materials of a prefab', {m['name'] for m in g['materials']} == {'Wood', 'Copper'} and g['images'][0]['uri'] == 'wood.png', g['materials'])

    # damaged files are refused or read in part, never more
    random.seed(5)
    for f in ('blender5.blend', 'blender3.blend', 'bones.fbx', 'level.unitypackage', 'quad.ply', 'one.stl'):
        d, codes = open(os.path.join(here, f), 'rb').read(), set()
        for _ in range(12):
            b = bytearray(d)
            for _ in range(random.randint(1, 8)): b[random.randrange(len(b))] = random.randrange(256)
            if random.random() < .3: b = b[:random.randrange(len(b))]
            broken = os.path.join(t, 'x.' + f.split('.')[-1])
            open(broken, 'wb').write(b)
            codes.add(subprocess.run([shot, '--unity' if f.endswith('unitypackage') else '--convert', broken, os.path.join(t, 'y.vxp' if f.endswith('unitypackage') else 'y.glb')], env=env, capture_output=True, timeout=300).returncode)
        check(f + ' damaged', codes <= {0, 1}, codes)

print(f'import: done, {len(bad)} failed')
sys.exit(bool(bad))
