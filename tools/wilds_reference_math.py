import itertools

import numpy as np


def trilinear(table, p):
    n = len(table)-1
    u = np.clip(p,0,1)*n
    i = np.minimum(u.astype(int),n-1)
    f = u-i
    result = np.zeros_like(p, dtype=float)
    for vertex in itertools.product((0,1), repeat=3):
        q = i+vertex
        w = np.prod(np.where(vertex,f,1-f),axis=-1)
        result += table[q[...,2],q[...,1],q[...,0]]*w[...,None]
    return result


def cubic(p, lattice):
    """Match the measured table, which is indexed by R, G, B."""
    n = len(lattice)-1
    u = np.clip(p,0,1)*n
    origin = np.minimum(u.astype(int),n-1)
    f = u-origin
    idx = np.clip(origin[:,:,None]+np.arange(-1,3),0,n)
    values = lattice[idx[:,0,:,None,None],idx[:,1,None,:,None],idx[:,2,None,None,:]]
    for axis in (2,1,0):
        a,b,c,d = np.moveaxis(values,-2,0)
        sa,sb,sc = b-a,c-b,d-c
        def slope(left,right):
            return np.divide(2*left*right,left+right,out=np.zeros_like(left),where=left*right>0)
        left,right = slope(sa,sb),slope(sb,sc)
        s=f[:,axis].reshape((len(p),)+(1,)*(b.ndim-1))
        values = b+s*(left+s*(3*sb-2*left-right+s*(left+right-2*sb)))
    return values


def lab(rgb):
    rgb = np.clip(rgb,0,1)
    linear = np.where(rgb <= .04045, rgb/12.92, ((rgb+.055)/1.055)**2.4)
    xyz = linear @ np.array([[.4124564,.2126729,.0193339],[.3575761,.7151522,.1191920],[.1804375,.0721750,.9503041]])
    xyz /= [.95047,1,1.08883]
    xyz = np.where(xyz > (6/29)**3, np.cbrt(xyz), xyz/(3*(6/29)**2)+4/29)
    X,Y,Z=xyz.T
    return np.column_stack((116*Y-16,500*(X-Y),200*(Y-Z)))

def de00(a,b):
    L1,a1,b1 = a.T
    L2,a2,b2 = b.T
    cm = (np.hypot(a1,b1)+np.hypot(a2,b2))/2
    g=.5*(1-np.sqrt(cm**7/(cm**7+25**7)))
    a1,a2=(1+g)*a1,(1+g)*a2
    c1,c2=np.hypot(a1,b1),np.hypot(a2,b2)
    h1,h2=np.degrees(np.arctan2(b1,a1))%360,np.degrees(np.arctan2(b2,a2))%360
    dh=h2-h1
    dh=np.where(c1*c2==0,0,(dh+180)%360-180)
    dH=2*np.sqrt(c1*c2)*np.sin(np.radians(dh/2))
    L=(L1+L2)/2
    C=(c1+c2)/2
    H=np.where(c1*c2==0,h1+h2,np.where(np.abs(h1-h2)<=180,(h1+h2)/2,np.where(h1+h2<360,(h1+h2+360)/2,(h1+h2-360)/2)))
    cos=lambda t:np.cos(np.radians(t))
    T=1-.17*cos(H-30)+.24*cos(2*H)+.32*cos(3*H+6)-.20*cos(4*H-63)
    sl=1+.015*(L-50)**2/np.sqrt(20+(L-50)**2)
    sc=1+.045*C
    sh=1+.015*C*T
    rt=-2*np.sqrt(C**7/(C**7+25**7))*np.sin(np.radians(60*np.exp(-((H-275)/25)**2)))
    dl,dc,dh=(L2-L1)/sl,(c2-c1)/sc,dH/sh
    return np.sqrt(np.maximum(0,dl**2+dc**2+dh**2+rt*dc*dh))

