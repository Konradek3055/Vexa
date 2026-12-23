# Builds the models of assets/vx/courtyard with Blender as a Python module (pip install bpy); run textures.py in the same folder first.
import bpy, bmesh, math, random, sys, json
from mathutils import Vector, Matrix
from bpy_extras.object_utils import world_to_camera_view as w2c

random.seed(4)
bpy.ops.wm.read_factory_settings(use_empty=True)
S=bpy.context.scene
col=S.collection
def mat(name,build):
    m=bpy.data.materials.new(name)
    try: m.use_nodes=True
    except Exception: pass
    nt=m.node_tree; b=next(n for n in nt.nodes if n.type=='BSDF_PRINCIPLED'); build(nt,b); return m
def N(nt,t,**k):
    n=nt.nodes.new(t)
    for a,v in k.items(): setattr(n,a,v)
    return n
def ramp(nt,src,stops):
    r=N(nt,'ShaderNodeValToRGB'); e=r.color_ramp.elements
    while len(e)<len(stops): e.new(.5)
    for x,(p,c) in zip(e,stops): x.position=p; x.color=(*c,1)
    nt.links.new(src,r.inputs[0]); return r.outputs[0]
def bump(nt,b,h,s=.5,d=.03):
    n=N(nt,'ShaderNodeBump'); n.inputs['Strength'].default_value=s; n.inputs['Distance'].default_value=d
    nt.links.new(h,n.inputs['Height']); nt.links.new(n.outputs[0],b.inputs['Normal'])
def noise(nt,vec,scale,det=6):
    n=N(nt,'ShaderNodeTexNoise'); n.inputs['Scale'].default_value=scale; n.inputs['Detail'].default_value=det
    nt.links.new(vec,n.inputs['Vector']); return n.outputs[0]
def pos(nt): return N(nt,'ShaderNodeNewGeometry').outputs['Position']
def math_(nt,op,a,b):
    n=N(nt,'ShaderNodeMath',operation=op)
    for i,x in enumerate((a,b)):
        if isinstance(x,(int,float)): n.inputs[i].default_value=x
        else: nt.links.new(x,n.inputs[i])
    return n.outputs[0]
def swz(nt,axis):          # wall coordinates from the world position
    s=N(nt,'ShaderNodeSeparateXYZ'); nt.links.new(pos(nt),s.inputs[0]); c=N(nt,'ShaderNodeCombineXYZ')
    if axis=='z': nt.links.new(s.outputs[0],c.inputs[0]); nt.links.new(s.outputs[1],c.inputs[1])
    else:
        nt.links.new(math_(nt,'ADD',s.outputs[0],s.outputs[1]),c.inputs[0]); nt.links.new(s.outputs[2],c.inputs[1])
    return c.outputs[0]
def brick(nt,vec,w,h,m=.02,sc=1):
    k=N(nt,'ShaderNodeTexBrick'); k.inputs['Scale'].default_value=sc; k.inputs['Brick Width'].default_value=w; k.inputs['Row Height'].default_value=h
    k.inputs['Mortar Size'].default_value=m; k.inputs['Mortar Smooth'].default_value=.6
    k.inputs['Color1'].default_value=(.0,.0,.0,1); k.inputs['Color2'].default_value=(1,1,1,1); k.inputs['Mortar'].default_value=(.5,.5,.5,1)
    nt.links.new(vec,k.inputs['Vector']); return k
def mixc(nt,f,a,b):
    n=N(nt,'ShaderNodeMix',data_type='RGBA')
    ins=[i for i in n.inputs if i.enabled]
    for i,x in zip(ins,(f,a,b)):
        if isinstance(x,(int,float)): i.default_value=x
        elif isinstance(x,tuple): i.default_value=(*x,1)
        else: nt.links.new(x,i)
    return next(o for o in n.outputs if o.enabled)
def wall(nt,b):
    k=brick(nt,swz(nt,'w'),.95,.42); n1=noise(nt,pos(nt),1.1); n2=noise(nt,pos(nt),9)
    c=ramp(nt,k.outputs['Color'],[(0,(.30,.235,.17)),(1,(.47,.39,.29))])
    c=mixc(nt,ramp(nt,n1,[(.42,(0,0,0)),(.68,(1,1,1))]),c,(.20,.17,.125))
    c=mixc(nt,math_(nt,'MULTIPLY',k.outputs['Fac'],.8),c,(.10,.085,.07))
    nt.links.new(c,b.inputs['Base Color']); b.inputs['Roughness'].default_value=.88
    bump(nt,b,math_(nt,'ADD',math_(nt,'MULTIPLY',k.outputs['Fac'],-1.0),math_(nt,'MULTIPLY',n2,.7)),.75,.045)
def floor(nt,b):
    k=brick(nt,swz(nt,'z'),1.5,1.0,.025); n1=noise(nt,pos(nt),.42,3); n2=noise(nt,pos(nt),7)
    c=ramp(nt,k.outputs['Color'],[(0,(.21,.175,.14)),(1,(.34,.29,.225))])
    c=mixc(nt,k.outputs['Fac'],c,(.05,.05,.035))
    wet=ramp(nt,n1,[(.50,(0,0,0)),(.57,(1,1,1))])
    c=mixc(nt,wet,c,(.055,.045,.038))
    nt.links.new(c,b.inputs['Base Color'])
    nt.links.new(ramp(nt,n1,[(.44,(.72,)*3),(.53,(.30,)*3),(.58,(.03,)*3)]),b.inputs['Roughness'])
    h=math_(nt,'ADD',math_(nt,'MULTIPLY',k.outputs['Fac'],-1.0),math_(nt,'MULTIPLY',n2,.6))
    dry=math_(nt,'SUBTRACT',1.0,wet)
    bump(nt,b,math_(nt,'MULTIPLY',h,dry),.8,.03)
def obj(nt): return N(nt,'ShaderNodeTexCoord').outputs['Object']
def wood(nt,b):
    w=N(nt,'ShaderNodeTexWave'); w.inputs['Scale'].default_value=1.2; w.inputs['Distortion'].default_value=2.2; w.inputs['Detail'].default_value=4; w.inputs['Detail Scale'].default_value=2.5
    m=N(nt,'ShaderNodeMapping'); m.inputs['Scale'].default_value=(.25,3.2,3.2); nt.links.new(obj(nt),m.inputs[0]); nt.links.new(m.outputs[0],w.inputs[0])
    nt.links.new(ramp(nt,w.outputs[0],[(0,(.235,.125,.055)),(1,(.40,.235,.11))]),b.inputs['Base Color']); b.inputs['Roughness'].default_value=.62; bump(nt,b,w.outputs[0],.35,.01)
def metal(c,r,rust=0,mt=1.0):
    def f(nt,b):
        b.inputs['Metallic'].default_value=mt
        n=noise(nt,obj(nt),5)
        nt.links.new(mixc(nt,ramp(nt,n,[(.5,(0,0,0)),(.64,(rust,)*3)]),c,(.16,.075,.035)),b.inputs['Base Color'])
        nt.links.new(ramp(nt,n,[(.3,(r*.7,)*3),(.7,(min(1,r*1.6),)*3)]),b.inputs['Roughness'])
    return f
def emit(c,s):
    def f(nt,b): b.inputs['Base Color'].default_value=(*c,1); b.inputs['Emission Color'].default_value=(*c,1); b.inputs['Emission Strength'].default_value=s
    return f
def leaf(nt,b):
    n=noise(nt,pos(nt),2.2); nt.links.new(ramp(nt,n,[(.35,(.035,.085,.015)),(.65,(.13,.20,.04))]),b.inputs['Base Color']); b.inputs['Roughness'].default_value=.5
    try: b.inputs['Transmission Weight'].default_value=.0; b.inputs['Subsurface Weight'].default_value=.25
    except Exception: pass

import os
def img(name,data=False):
    i=bpy.data.images.load(os.path.abspath(name),check_existing=True)
    if data: i.colorspace_settings.name='Non-Color'
    return i
def tex(n):
    def f(nt,b):
        t=N(nt,'ShaderNodeTexImage'); t.image=img(n+'.jpg'); nt.links.new(t.outputs[0],b.inputs['Base Color'])
        r=N(nt,'ShaderNodeTexImage'); r.image=img(n+'_r.jpg',True); q=N(nt,'ShaderNodeSeparateColor'); nt.links.new(r.outputs[0],q.inputs[0])
        nt.links.new(q.outputs[1],b.inputs['Roughness']); nt.links.new(q.outputs[2],b.inputs['Metallic'])
        m=N(nt,'ShaderNodeTexImage'); m.image=img(n+'_n.jpg',True); k=N(nt,'ShaderNodeNormalMap'); nt.links.new(m.outputs[0],k.inputs['Color']); nt.links.new(k.outputs[0],b.inputs['Normal'])
    return f
def plain(c,r,mt=0.0):
    def f(nt,b): b.inputs['Base Color'].default_value=(*c,1); b.inputs['Roughness'].default_value=r; b.inputs['Metallic'].default_value=mt
    return f
M=dict(wall=mat('Stone wall',tex('wall')),floor=mat('Wet floor',tex('floor')),wood=mat('Crate wood',tex('wood')),iron=mat('Iron',tex('iron')),red=mat('Barrel red',tex('red')),
 white=mat('Drone shell',plain((.80,.81,.83),.24,.05)),dark=mat('Drone dark',plain((.035,.037,.042),.35,.6)),cyan=mat('Core',emit((.03,.50,1.0),3.5)),warm=mat('Flame',emit((1.0,.36,.06),9)),leaf=mat('Ivy',plain((.075,.14,.025),.5)),
 orange=mat('Accent',plain((.95,.28,.03),.35,.1)))
SCALE=dict(wall=4.5,floor=12.0,wood=1.25,iron=.8,red=1.6)
part='yard'; parts={}
def add(name,bm,m,loc=(0,0,0),rot=(0,0,0),bev=0,smooth=False):
    me=bpy.data.meshes.new(name); bm.to_mesh(me); bm.free(); o=bpy.data.objects.new(name,me); col.objects.link(o)
    o.location=loc; o.rotation_euler=rot; me.materials.append(M[m]); o['m']=m; o['part']=part
    if smooth:
        for p in me.polygons: p.use_smooth=True
    if bev: x=o.modifiers.new('b','BEVEL'); x.width=bev; x.segments=2; x.limit_method='ANGLE'
    return o
def box(name,size,m,loc,rot=(0,0,0),bev=.03):
    bm=bmesh.new(); bmesh.ops.create_cube(bm,size=1); bmesh.ops.scale(bm,vec=size,verts=bm.verts); return add(name,bm,m,loc,rot,bev)
def cyl(name,r,h,m,loc,rot=(0,0,0),r2=None,seg=40,bev=0):
    bm=bmesh.new(); bmesh.ops.create_cone(bm,cap_ends=True,segments=seg,radius1=r,radius2=r if r2 is None else r2,depth=h)
    o=add(name,bm,m,loc,rot,bev)
    for p in o.data.polygons:
        if len(p.vertices)==4: p.use_smooth=True
    return o
def sph(name,r,m,loc,scale=(1,1,1)):
    bm=bmesh.new(); bmesh.ops.create_uvsphere(bm,u_segments=48,v_segments=24,radius=r); o=add(name,bm,m,loc,smooth=True); o.scale=scale; return o
def torus(name,R,r,m,loc,rot=(0,0,0)):
    bm=bmesh.new(); a,b=64,14; vs=[]
    for i in range(a):
        t=2*math.pi*i/a
        vs.append([bm.verts.new(((R+r*math.cos(2*math.pi*j/b))*math.cos(t),(R+r*math.cos(2*math.pi*j/b))*math.sin(t),r*math.sin(2*math.pi*j/b))) for j in range(b)])
    for i in range(a):
        for j in range(b): bm.faces.new((vs[i][j],vs[(i+1)%a][j],vs[(i+1)%a][(j+1)%b],vs[i][(j+1)%b]))
    return add(name,bm,m,loc,rot,smooth=True)
def arches(name,n,span,pier,spring,top,thick,loc,rot):
    """a wall with n arches along local x"""
    bm=bmesh.new(); L=n*(span+pier)+pier; x=0; seg=24
    def quad(pts):
        f=[bm.verts.new((p[0],-thick/2,p[1])) for p in pts]; b_=[bm.verts.new((p[0],thick/2,p[1])) for p in pts]; k=len(pts)
        bm.faces.new(f); bm.faces.new(b_[::-1])
        for i in range(k): bm.faces.new((f[i],b_[i],b_[(i+1)%k],f[(i+1)%k]))
    for i in range(n+1):
        quad([(x,0),(x+pier,0),(x+pier,top),(x,top)])
        if i<n:
            c=x+pier+span/2; r=span/2
            P=[(c-r*math.cos(math.pi*j/seg),spring+r*math.sin(math.pi*j/seg)) for j in range(seg+1)]
            for a,b in zip(P,P[1:]): quad([a,b,(b[0],top),(a[0],top)])
        x+=pier+span
    bmesh.ops.translate(bm,verts=bm.verts,vec=(-L/2,0,0)); bmesh.ops.recalc_face_normals(bm,faces=bm.faces)
    return add(name,bm,'wall',loc,rot)
box('Floor',(70,70,.4),'floor',(0,8,-.2),bev=0)
arches('Arcade back',5,3.0,1.1,3.0,6.4,1.1,(0,13,0),(0,0,0))
arches('Arcade left',5,3.0,1.1,3.0,6.4,1.0,(-9.3,2.5,0),(0,0,math.pi/2))
arches('Arcade right',5,3.0,1.1,3.0,6.4,1.0,(9.3,2.5,0),(0,0,math.pi/2))
for x,y,sx,sy in ((0,13,22,1.6),(-9.3,2.5,1.5,22),(9.3,2.5,1.5,22)):
    box('Cornice',(sx,sy,.35),'wall',(x,y,6.55),bev=.05); box('Cornice 2',(sx-.25,sy-.25,.28),'wall',(x,y,2.62) if 0 else (x,y,6.95),bev=.05)
for i in range(11): 
    if i not in (3,4,8): box('Merlon',(1.05,.9,.9),'wall',(-10+2*i,13,7.5),(0,0,random.uniform(-.05,.05)),.05)
for i in range(6): cyl('Column far',.55,5.5,'wall',(-15+6*i,21,2.7),r2=.45); box('Cap',(1.5,1.5,.4),'wall',(-15+6*i,21,5.6))
for i in range(4): box('Step',(5.2-i*.0,.5,.18*(i+1)),'wall',(0,10.9+i*.42,.09*(i+1)),bev=.02)
# portal in the middle arch
def crate(name,s,loc,rot):
    ob=[box(name,(s*.94,)*3,'wood',loc,rot,.01)]; R=Matrix.Translation(loc)@__import__('mathutils').Euler(rot).to_matrix().to_4x4(); t=.1*s; e=s/2-t/2
    for a in range(3):
        for u in (-e,e):
            for v in (-e,e):
                d=[t]*3; d[a]=s*1.0; p=[0]*3; p[(a+1)%3]=u; p[(a+2)%3]=v
                o=box(name+' edge',d,'wood',R@Vector(p),rot,.008); ob.append(o)
    for u in (-1,1):
        for v in (-1,1):
            for w in (-1,1): ob.append(box(name+' corner',(.17*s,)*3,'iron',R@Vector((u*(s/2-.075*s),v*(s/2-.075*s),w*(s/2-.075*s))),rot,.01))
    return ob
part='crate'; crate('Crate',1.0,(0,0,0),(0,0,0)); part='skip'
crate('Crate 1',1.25,(3.1,3.2,.625),(0,0,.18)); crate('Crate 2',1.25,(4.55,3.6,.625),(0,0,-.12)); crate('Crate 3',1.25,(3.75,3.45,1.88),(0,0,.35)); crate('Crate 5',.9,(5.4,1.5,.45),(0,0,.6))
sel=crate('Crate 4',1.1,(3.35,1.85,3.35),(.42,.5,.25))
def barrel(loc,rot=(0,0,0),m='red'):
    R=Matrix.Translation(loc)@__import__('mathutils').Euler(rot).to_matrix().to_4x4()
    cyl('Barrel',.42,1.2,m,loc,rot,bev=.02)
    for z in (-.58,-.2,.2,.58): torus('Hoop',.425,.028,'iron',R@Vector((0,0,z)),rot)
part='barrel'; barrel((0,0,0)); part='skip'
barrel((-4.9,3.3,.6)); barrel((-5.9,3.9,.6)); barrel((-5.3,2.2,.42),(math.pi/2,0,.7),'iron'); barrel((6.6,4.6,.6),m='iron')
# drone
D=Vector((0,0,0)); part='drone'
sph('Drone',.62,'white',D,(1,1,.92)); torus('Drone belt',.635,.055,'dark',D); torus('Drone wing',.92,.035,'orange',D+Vector((0,0,.02)),(.12,.10,0))
eye=Vector((.30,-.52,.10)); q=eye.to_track_quat('Z','Y').to_euler()
cyl('Drone face',.33,.2,'dark',D+eye*.88,q,bev=.03); torus('Drone eye',.22,.028,'cyan',D+eye*1.05,q); sph('Drone pupil',.085,'cyan',D+eye*1.05)
for a in (0.7,2.6,4.6): 
    p=Vector((math.cos(a)*.92,math.sin(a)*.92,.02)); cyl('Rotor',.15,.12,'dark',D+p,bev=.02); cyl('Thruster',.07,.05,'cyan',D+p-Vector((0,0,.085)))
cyl('Drone neck',.05,.35,'dark',D+Vector((.1,.05,.7))); sph('Antenna',.05,'orange',D+Vector((.1,.05,.9)))
part='yard'
def light(kind,loc,e,c,**k):
    return
def light_(kind,loc,e,c,**k):
    l=bpy.data.lights.new(kind,kind); l.energy=e; l.color=c
    for a,v in k.items(): setattr(l,a,v)
    o=bpy.data.objects.new(kind,l); o.location=loc; col.objects.link(o); return o
light('POINT',D+Vector((.35,-.8,-.2)),45,(.15,.72,1),shadow_soft_size=.25)
def lantern(x,y,z=2.75,s=1):
    box('Bracket',(.5,.07,.07),'iron',(x-.25*s*-1 if 0 else x+s*.25,y,z+.45)); cyl('Lantern top',.2,.16,'iron',(x,y,z+.27),r2=.04,seg=8); cyl('Lantern base',.16,.05,'iron',(x,y,z-.24),seg=8)
    for a in range(4): cyl('Rod',.012,.46,'iron',(x+.13*math.cos(a*1.57+.78),y+.13*math.sin(a*1.57+.78),z),seg=8)
    sph('Flame',.075,'warm',(x,y,z-.05),(1,1,1.6)); light('POINT',(x,y,z),130,(1,.5,.2),shadow_soft_size=.09)
for y in (-1.6,2.5,6.6): lantern(-8.35,y,s=-1); lantern(8.35,y)
for x in (-2.05,2.05): lantern(x,12.0,s=0)
# the crystal on a pedestal in the middle arch
cyl('Pedestal',.6,.5,'wall',(0,12.6,.95),seg=8,bev=.04)
bm=bmesh.new(); bmesh.ops.create_cone(bm,cap_ends=False,segments=6,radius1=.36,radius2=0,depth=.9); g=bm.verts[:]; bmesh.ops.translate(bm,verts=g,vec=(0,0,.45))
r=bmesh.ops.create_cone(bm,cap_ends=False,segments=6,radius1=.36,radius2=0,depth=.6); bmesh.ops.rotate(bm,verts=r['verts'],matrix=Matrix.Rotation(math.pi,3,'X')); bmesh.ops.translate(bm,verts=r['verts'],vec=(0,0,-.3))
add('Crystal',bm,'cyan',(0,12.6,2.35)); light('POINT',(0,11.9,2.3),420,(.1,.7,1),shadow_soft_size=.3)
# ivy
def ivy(cx,cy,cz,w,h,nx,ny,n):
    bm=bmesh.new(); tx,ty=-ny,nx
    for _ in range(n):
        u=random.gauss(0,.33)*w; t=random.random()**1.7; v=-t*h*(1-.75*min(1,abs(u)/w)); d=random.uniform(.0,.16)
        p=Vector((cx+tx*u+nx*d,cy+ty*u+ny*d,cz+v)); s=random.uniform(.05,.11)
        q=Matrix.Rotation(random.uniform(0,6.3),3,(nx,ny,.3)) @ Matrix.Rotation(random.uniform(-.7,.7),3,'Z')
        a=Vector((tx,ty,0)); b=Vector((nx*.35,ny*.35,-.94)); a=q@a; b=q@b
        bm.faces.new([bm.verts.new(p+x) for x in (b*-s*.2,a*s*.55+b*s*.35,b*s*1.2,-a*s*.55+b*s*.35)])
    add('Ivy',bm,'leaf')
ivy(-5.9,12.4,7.0,2.6,4.6,0,-1,9000); ivy(6.3,12.4,7.0,1.9,3.4,0,-1,6000); ivy(-8.75,5.2,7.0,2.4,4.2,1,0,8000); ivy(8.75,0.7,7.0,2.2,4.5,-1,0,8000); ivy(-8.75,-2.6,7,1.6,3,1,0,4500)
bm=bmesh.new()
for _ in range(900):
    x,y=random.uniform(-9,9),random.uniform(-6,12)
    if abs(x)<5 and random.random()<.75: continue
    s=random.uniform(.03,.07); a=random.uniform(0,6.3); c,d=math.cos(a)*s,math.sin(a)*s
    bm.faces.new([bm.verts.new((x+u,y+v,.012+random.random()*.02)) for u,v in ((c,d),(-d*.5,c*.5),(-c,-d),(d*.5,-c*.5))])
add('Leaves',bm,'leaf')
for _ in range(60):
    r_=random.uniform(.05,.2); bm=bmesh.new(); bmesh.ops.create_icosphere(bm,subdivisions=2,radius=r_)
    for v in bm.verts: v.co*=random.uniform(.8,1.1)
    x=random.choice((-1,1))*random.uniform(5.5,8.6); add('Rubble',bm,'wall',(x,random.uniform(-3,12),r_*.5))

deps=bpy.context.evaluated_depsgraph_get()
bpy.context.view_layer.update()
def flat(o):
    """modifiers applied, texture coordinates from the side a face looks to"""
    ev=o.evaluated_get(bpy.context.evaluated_depsgraph_get()); me=bpy.data.meshes.new_from_object(ev); w=o.matrix_world.copy(); m=o['m']; k=SCALE.get(m,1.0)
    world=m in('wall','floor')
    if world: me.transform(w)
    uv=me.uv_layers.new(name='UV') if not me.uv_layers else me.uv_layers[0]
    long=max(range(3),key=lambda a:o.dimensions[a]) if m=='wood' else 0
    for p in me.polygons:
        n=p.normal; a=max(range(3),key=lambda i:abs(n[i]))
        for l in p.loop_indices:
            c=me.vertices[me.loops[l].vertex_index].co
            if a==2: u,v=c.x,c.y
            elif a==1: u,v=c.x*(1 if n.y<0 else -1),c.z
            else: u,v=c.y*(1 if n.x>0 else -1),c.z
            if m=='wood' and ((long==2 and a!=2) or (long==1 and a==2)): u,v=v,u
            if m in('red','iron') and o.name.startswith('Barrel'): u,v=math.atan2(c.y,c.x)*.42,c.z
            uv.data[l].uv=(u/k,v/k)
    if not world: me.transform(w)
    q=bpy.data.objects.new(o.name,me); col.objects.link(q); q['part']=o['part']; q['m']=m; return q
src=[o for o in col.objects if o.type=='MESH' and o['part']!='skip']
done=[flat(o) for o in src]
for o in list(col.objects):
    if o not in done: bpy.data.objects.remove(o)
for part in ('yard','crate','barrel','drone'):
    bpy.ops.object.select_all(action='DESELECT'); out=[]
    for m in M:
        g=[o for o in done if o['part']==part and o['m']==m]
        if not g: continue
        for o in bpy.context.selected_objects: o.select_set(False)
        for o in g: o.select_set(True)
        bpy.context.view_layer.objects.active=g[0]
        keep=g[0]; done=[o for o in done if o not in g]
        if len(g)>1: bpy.ops.object.join()
        out.append(keep)
    for o in bpy.context.selected_objects: o.select_set(False)
    for o in out: o.select_set(True)
    bpy.ops.export_scene.gltf(filepath=f'{part}.glb',use_selection=True,export_format='GLB',export_image_format='AUTO',export_yup=True,export_apply=True)
    print(part,sum(len(o.data.polygons) for o in out))
