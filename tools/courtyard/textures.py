# Tileable surface textures (colour, normal, roughness/metal) made from noise. Own work, no sources.
import numpy as np, sys
from PIL import Image
rng=np.random.default_rng(7)
def noise(n,f,oct=5,seed=0,gain=.5):
    out=np.zeros((n,n),np.float32); amp=1; tot=0; r=np.random.default_rng(seed)
    y,x=np.mgrid[0:n,0:n].astype(np.float32)/n
    for o in range(oct):
        k=f*2**o
        if k>n//2: break
        g=r.random((k,k),dtype=np.float32); u,v=x*k,y*k; i,j=u.astype(int),v.astype(int); a,b=u-i,v-j
        a=a*a*a*(a*(a*6-15)+10); b=b*b*b*(b*(b*6-15)+10); i1,j1=(i+1)%k,(j+1)%k
        out+=amp*((g[j,i]*(1-a)+g[j,i1]*a)*(1-b)+(g[j1,i]*(1-a)+g[j1,i1]*a)*b); tot+=amp; amp*=gain
    return out/tot
def ss(a,b,x): t=np.clip((x-a)/(b-a),0,1); return t*t*(3-2*t)
def mix(a,b,t): return a*(1-t[...,None])+b*t[...,None]
def bricks(n,cols,rows,mortar,seed,warp=0.0):
    y,x=np.mgrid[0:n,0:n].astype(np.float32)/n
    if warp: x=(x+(noise(n,16,4,seed+50)-.5)*warp)%1; y=(y+(noise(n,16,4,seed+51)-.5)*warp)%1
    v=y*rows; r=np.floor(v).astype(int); off=np.where(r%2,.5,0.)
    u=x*cols+off; c=np.floor(u).astype(int)%cols; fu,fv=u-np.floor(u),v-r
    dx=np.minimum(fu,1-fu)/cols; dy=np.minimum(fv,1-fv)/rows; d=np.minimum(dx,dy)
    # rounded corners
    rr=.35*mortar*3; q=np.hypot(np.maximum(rr-dx,0),np.maximum(rr-dy,0)); d=np.where((dx<rr)&(dy<rr),rr-q,d)
    tone=np.random.default_rng(seed).random((rows,cols),dtype=np.float32)[r%rows,c]
    return ss(mortar*.45,mortar*1.5,d),tone
def normal(h,strength):
    n=h.shape[0]; dx=(np.roll(h,-1,1)-np.roll(h,1,1))*strength*n/1024; dy=(np.roll(h,-1,0)-np.roll(h,1,0))*strength*n/1024
    N=np.stack([-dx,dy,np.ones_like(h)],-1); N/=np.linalg.norm(N,axis=-1,keepdims=True); return N*.5+.5
def save(name,a,q=90): Image.fromarray((np.clip(a,0,1)*255+.5).astype(np.uint8)).save(name,quality=q,subsampling=0 if 'n.' in name else 2)
def srgb(a): a=np.clip(a,0,1); return np.where(a<=.0031308,a*12.92,1.055*a**(1/2.4)-.055)
def mr(rough,metal=None): return np.stack([np.ones_like(rough),rough,metal if metal is not None else np.zeros_like(rough)],-1)
def C(*c): return np.array(c,np.float32)
def wall(n=1024):
    k,t=bricks(n,5,10,.006,3,.012); a=noise(n,4,6,11); b=noise(n,24,5,12); c=noise(n,3,4,13)
    col=mix(C(.30,.235,.17)[None,None],C(.49,.41,.31)[None,None],t)*(.72+.56*b[...,None]); col=mix(col,C(.20,.165,.12)[None,None]*(.7+.6*b[...,None]),ss(.5,.66,a)*.75)
    pits=ss(.62,.7,noise(n,40,4,14)); col*=1-.45*pits[...,None]
    col=mix(C(.11,.095,.075)[None,None]*(.7+.6*b[...,None]),col,k); col=mix(col,C(.11,.12,.06)[None,None],ss(.60,.72,c)*(1-k*.7)*.7)
    h=k*1.0+b*.35*k+t*.25*k-pits*.12; save('wall.jpg',srgb(col)); save('wall_n.jpg',normal(h,3.2)); save('wall_r.jpg',mr(.78+.18*b))
def floor(n=2048):
    k,t=bricks(n,8,12,.0032,5,.004); a=noise(n,5,4,21,.42); b=noise(n,30,5,22); c=noise(n,6,5,23)
    col=mix(C(.20,.165,.13)[None,None],C(.36,.305,.235)[None,None],t)*(.7+.6*b[...,None]); col*=(.8+.4*c[...,None])
    col=mix(C(.05,.05,.035)[None,None],col,k); wet=ss(.485,.53,a-.03*k+.03*(b-.5)); damp=ss(.40,.50,a)
    col=mix(col,col*.38,damp); h=(k+b*.3*k+t*.3*k)*(1-wet)+wet*.9
    rough=.80+.12*b; rough=rough*(1-damp)+.34*damp; rough=rough*(1-wet)+.035*wet
    save('floor.jpg',srgb(col)); save('floor_n.jpg',normal(h,6)); save('floor_r.jpg',mr(rough),93)
def wood(n=512):
    y,x=np.mgrid[0:n,0:n].astype(np.float32)/n; w=noise(n,4,5,31); fine=np.repeat(noise(n,64,3,32)[:,:1],n,1)*.5+.5*noise(n,64,3,33)
    p=np.floor(y*4); e=np.minimum(y*4-p,1-(y*4-p)); gap=ss(.012,.04,e); tone=np.random.default_rng(2).random(4)[p.astype(int)%4]
    g=np.sin((y*4*9+w*7+np.sin(x*6.283)*.6+tone*9)*3.0)*.5+.5; g=g*.6+fine*.4
    col=mix(C(.20,.105,.045)[None,None],C(.46,.275,.13)[None,None],g)*(.75+.4*tone[...,None]); col*=(.15+.85*gap)[...,None]
    save('wood.jpg',srgb(col)); save('wood_n.jpg',normal(gap*1.2+g*.25,2.5)); save('wood_r.jpg',mr(.5+.22*(1-g)))
def metal(name,c,rough,rust,mt,seed,n=512):
    a=noise(n,4,6,seed); b=noise(n,32,4,seed+1); r=ss(.54,.64,a)*rust; sc=ss(.7,.74,noise(n,20,3,seed+2))*.5
    col=mix(C(*c)[None,None]*(.85+.3*b[...,None]),C(.17,.075,.032)[None,None]*(.6+.8*b[...,None]),r)
    save(name+'.jpg',srgb(col)); save(name+'_n.jpg',normal(b*.4*r+a*.3,2)); save(name+'_r.jpg',mr(np.clip(rough*(.7+.7*a)+.4*r+sc*.1,0,1),mt*(1-r*.8)))
wall(); floor(); wood(); metal('iron',(.16,.16,.17),.42,.9,1.0,41); metal('red',(.46,.035,.02),.36,.9,.0,51)
