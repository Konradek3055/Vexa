#!/usr/bin/env python3
"""Files of other programs through the importer: python3 tests/import/check.py build/shot
The .blend files were saved by Blender 3.6 (packed with gzip) and 5.3, the .fbx by Blender, the package holds what Unity writes for a small scene."""
import json, os, random, struct, subprocess, sys, tempfile, zipfile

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


def points(path, t):
    """Every point of a model at a moment of its first animation, worked out from the file alone."""
    d = open(path, 'rb').read()
    n = struct.unpack_from('<I', d, 12)[0]
    j, b = json.loads(d[20:20 + n]), d[28 + n:]

    def read(i):
        a = j['accessors'][i]
        v = j['bufferViews'][a['bufferView']]
        kind, k = {5126: 'f', 5125: 'I', 5123: 'H', 5121: 'B'}[a['componentType']], {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}[a['type']]
        x = struct.unpack_from(f'<{a["count"] * k}{kind}', b, v.get('byteOffset', 0) + a.get('byteOffset', 0))
        return [x[i:i + k] for i in range(0, len(x), k)]

    def mul(a, c): return [[sum(a[r][k] * c[k][q] for k in range(4)) for q in range(4)] for r in range(4)]

    def place(o):
        (x, y, z, w), s, t = o['rotation'], o['scale'], o['translation']
        r = [[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)], [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]
        return [[r[i][k] * s[k] for k in range(3)] + [t[i]] for i in range(3)] + [[0, 0, 0, 1]]

    now = [dict({'translation': (0, 0, 0), 'rotation': (0, 0, 0, 1), 'scale': (1, 1, 1)}, **{k: v for k, v in x.items() if k in ('translation', 'rotation', 'scale')}) for x in j['nodes']]
    for c in j['animations'][0]['channels']:
        s = j['animations'][0]['samplers'][c['sampler']]
        k, v = [x[0] for x in read(s['input'])], read(s['output'])
        i = max([q for q in range(len(k)) if k[q] <= t + 1e-6] or [0])
        m = min(i + 1, len(k) - 1)
        f = min(1, max(0, (t - k[i]) / (k[m] - k[i]))) if m > i else 0
        x = [a + (e - a) * f for a, e in zip(v[i], v[m])]
        if c['target']['path'] == 'rotation': x = [a / sum(e * e for e in x) ** .5 for a in x]
        now[c['target']['node']][c['target']['path']] = x
    above = {c: i for i, x in enumerate(j['nodes']) for c in x.get('children', [])}
    world = {}

    def where(i):
        if i not in world: world[i] = mul(where(above[i]), place(now[i])) if i in above else place(now[i])
        return world[i]
    out = []
    for i, x in enumerate(j['nodes']):
        if 'mesh' not in x: continue
        skin = None
        if 'skin' in x:
            s = j['skins'][x['skin']]
            skin = [mul(where(k), [[m[q * 4 + r] for q in range(4)] for r in range(4)]) for k, m in zip(s['joints'], read(s['inverseBindMatrices']))]
        for p in j['meshes'][x['mesh']]['primitives']:
            a = p['attributes']
            held = list(zip(read(a['JOINTS_0']), read(a['WEIGHTS_0']))) if skin else None
            for n, v in enumerate(read(a['POSITION'])):
                v = (*v, 1)
                m = [(skin[q], w) for q, w in zip(*held[n]) if w] if skin else [(where(i), 1)]
                out.append([sum(w * sum(q[r][k] * v[k] for k in range(4)) for q, w in m) for r in range(3)])
    return out


def triangles(g): return sum(g['accessors'][p['indices']]['count'] // 3 for m in g['meshes'] for p in m['primitives'])


with tempfile.TemporaryDirectory() as t:
    for f in ('blender5.blend', 'blender3.blend'):
        g, log = convert(f, t)
        check(f, g is not None, log)
        if not g: continue
        check(f + ' triangles', triangles(g) == 12 + 960 + 15744, triangles(g))
        m = {x['name']: x for x in g['materials']}
        check(f + ' materials', set(m) == {'Red', 'Checks', 'Gold', 'Glow'} and m['Gold']['pbrMetallicRoughness']['metallicFactor'] == 1 and 'baseColorTexture' in m['Checks']['pbrMetallicRoughness'], list(m))
        check(f + ' light of its own', m['Glow']['extensions']['KHR_materials_emissive_strength']['emissiveStrength'] == 3)
        n = {x['name']: x for x in g['nodes']}
        ball = n['Ball']['translation']
        check(f + ' places', abs(ball[0] - 2.63) < .01 and abs(ball[2] - 1.44) < .01 and g['nodes'].index(n['Ball']) in n['Box']['children'], ball)
        check(f + ' says what is missing', 'Bevel' in log, log)
    # mirrored halves around another object, smooth surfaces, a form of the mesh, a skeleton, things on bones and on others: each point lies where Blender itself has it
    g, log = convert('moving.blend', t)
    check('moving.blend', g is not None and len(g.get('skins', [])) == 1 and g['animations'][0]['name'] == 'Scene' and 'without' not in log.lower(), log)
    if g:
        for frame, want in json.load(open(os.path.join(here, 'moving.json'))).items():
            have = points(os.path.join(t, 'moving.blend.glb'), (int(frame) - 1) / 24)
            far = max(min(sum((a - b) ** 2 for a, b in zip(p, q)) for q in have) ** .5 for p in want)
            check(f'moving.blend as in Blender, frame {frame}', far < 0.001, far)
    p = os.path.join(t, 'film.vxp')
    r = subprocess.run([shot, '--animation', os.path.join(here, 'moving.blend'), p], env=env, capture_output=True, text=True, timeout=300)
    check('a film of a scene of Blender', r.returncode == 0, r.stderr)
    if r.returncode == 0:
        j = json.load(open(p, encoding='utf-8'))
        f = j['films']['moving']
        k = {x['camera']: x['curves'] for x in f['tracks'] if 'camera' in x}
        check('its cameras', list(k) == ['Cam', 'Two'] and len(k['Cam']['pos']) > 2 and len(k['Two']['pos']) == 1 and k['Two']['pos'][0]['v'] == [0, 1, 5], k.keys())
        check('its cuts', [(c['t'], c['camera']) for x in f['tracks'] for c in x.get('cuts', [])] == [(0, 'Cam'), (.5, 'Two')], f['tracks'])
        check('its length', f['fps'] == 24 and abs(f['length'] - 20 / 24) < .001 and j['kind'] == 'film', f['length'])
        e = j['scenes'][f['scene']]['entities']
        check('its lamps', [(x['light'], x['pos']) for x in e if 'light' in x] == [('spot', [0, 5, 0])], e)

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

    # houses of a survey: one over the edge between two tiles, a shed that is left out, a second file that shares a tile
    def house(e, n, w, h):
        ring = [(e, n), (e + w, n), (e + w, n + w), (e, n + w), (e, n)]
        faces = [' '.join(f'{a} {b} {z}' for a, b in ring) for z in (100, 100 + h)]
        return f'<bldg:Building gml:id="x"><bldg:measuredHeight uom="m">{h}</bldg:measuredHeight>' + ''.join(f'<gml:posList srsDimension="3">{f}</gml:posList>' for f in faces) + '</bldg:Building>'
    tiles = os.path.join(t, 'houses')
    for name, all_ in (('a', [house(1090, 8950, 20, 7.5), house(1010, 8980, 3, 2)]), ('b', [house(1030, 8910, 10, 30)])):
        with zipfile.ZipFile(os.path.join(t, name + '.zip'), 'w', zipfile.ZIP_DEFLATED) as z: z.writestr('part.gml', '<core:CityModel>' + ''.join(all_) + '</core:CityModel>')
        r = subprocess.run([shot, '--houses', os.path.join(t, name + '.zip'), tiles], capture_output=True, text=True, timeout=60)
        check('houses ' + name, r.returncode == 0 and r.stdout.startswith('1 '), r.stdout + r.stderr)
    d = open(os.path.join(tiles, '0_0.vxb'), 'rb').read()
    check('houses in one tile', os.listdir(tiles) == ['0_0.vxb'] and struct.unpack('<4sIBBH', d[:12]) == (b'VXB1', 2, 4, 1, 75) and struct.unpack('<8H', d[12:28]) == (900, 500, 1100, 500, 1100, 300, 900, 300), d)

    # damaged files are refused or read in part, never more
    random.seed(5)
    for f in ('blender5.blend', 'blender3.blend', 'moving.blend', 'bones.fbx', 'level.unitypackage', 'quad.ply', 'one.stl'):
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
