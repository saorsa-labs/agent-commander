# Draws Fae in flight. Wings are birch leaves: a midrib, veins that stop short of a toothed edge.
import math,sys
KIND=sys.argv[1] if len(sys.argv)>1 else 'full'
PALE=KIND=='pale'
def bez(p,t):
    a,b,c,d=p; u=1-t
    return tuple(u**3*a[i]+3*u*u*t*b[i]+3*u*t*t*c[i]+t**3*d[i] for i in (0,1))
def f(p): return f"{p[0]:.1f} {p[1]:.1f}"
def leaf(base,tip,c1,c2,d1,d2,teeth=11,depth=2.6):
    """c1,c2 shape one edge from base to tip, d1,d2 the other."""
    ea=(base,c1,c2,tip); eb=(base,d1,d2,tip)
    cen=((base[0]+tip[0])/2,(base[1]+tip[1])/2)
    def edge(e):
        pts=[bez(e,0)]
        t0=.16
        pts.append(bez(e,t0))
        for i in range(teeth):
            t=t0+(1-t0)*(i+.72)/teeth; q=bez(e,t); r=bez(e,t0+(1-t0)*(i+1)/teeth)
            dx,dy=q[0]-cen[0],q[1]-cen[1]; L=math.hypot(dx,dy) or 1
            k=depth*math.sin(math.pi*min(1,(i+1)/teeth)*.92)+.4
            pts.append((q[0]+dx/L*k,q[1]+dy/L*k)); pts.append(r)
        return pts
    A=edge(ea); B=edge(eb)[::-1]
    d="M"+f(A[0])+" L"+" L".join(f(p) for p in A[1:])+" L"+" L".join(f(p) for p in B[1:])+" Z"
    mid=[tuple((bez(ea,t)[i]+bez(eb,t)[i])/2 for i in (0,1)) for t in [x/12 for x in range(13)]]
    rib="M"+f(mid[0])+" L"+" L".join(f(p) for p in mid[1:11])
    v=""
    for t in (.2,.33,.46,.59,.71):
        m=tuple((bez(ea,t)[i]+bez(eb,t)[i])/2 for i in (0,1))
        for e in (ea,eb):
            q=bez(e,min(.97,t+.13)); q=(m[0]+(q[0]-m[0])*.84,m[1]+(q[1]-m[1])*.84)
            c=bez(e,t+.03); c=(m[0]+(c[0]-m[0])*.42,m[1]+(c[1]-m[1])*.42)
            v+=f"M{f(m)} Q{f(c)} {f(q)} "
    return d,rib,v
def wing(l,fill,w=2.2,op=1):
    d,rib,v=l
    return f'<g opacity="{op}"><path d="{d}" fill="url(#{fill})"/><path d="{rib}" fill="none" stroke="#FCFBF8" stroke-opacity=".8" stroke-width="{w}" stroke-linecap="round"/><path d="{v}" fill="none" stroke="#FCFBF8" stroke-opacity=".5" stroke-width="{w*.55:.2f}" stroke-linecap="round"/></g>'
R1=leaf((138,110),(226,8),(126,58),(164,12),(240,62),(196,124))
R2=leaf((138,114),(236,152),(166,94),(212,104),(212,174),(158,158),9,2.2)
L1=leaf((120,108),(34,14),(130,60),(94,16),(20,72),(62,124))
L2=leaf((120,114),(24,152),(92,96),(48,106),(48,172),(102,154),9,2.2)
bodice='M112 100 C108 114 111 130 117 146 C126 156 144 156 156 144 C152 126 149 110 142 97 C134 92 119 92 112 100 Z'
S=[(leaf((126,136),(152,240),(104,160),(116,210),(158,204),(150,160),8,1.6),'s4'),
   (leaf((150,132),(214,214),(152,164),(180,204),(204,178),(178,144),8,1.6),'s4'),
   (leaf((132,136),(178,246),(114,172),(140,224),(182,208),(162,156),8,1.6),'s3'),
   (leaf((146,134),(204,234),(138,172),(166,216),(196,190),(170,148),8,1.6),'s2'),
   (leaf((122,128),(188,240),(118,176),(150,218),(182,196),(158,140),9,1.6),'s1')]
hair='M121 52 C107 54 102 66 105 78 C108 72 112 68 118 67 C130 66 134 76 133 87 C134 100 142 110 157 117 C172 124 184 121 193 113 C182 113 175 107 169 98 C162 86 156 76 149 66 C142 55 131 50 121 52 Z'
face='M105 77 C106 69 113 65 121 66 C130 67 134 76 131 85 C128 93 120 97 114 95 C108 92 104 85 105 77 Z'
neck='M120 88 L133 84 L140 101 L121 104 Z'
armb='M139 102 C146 112 140 128 126 140 C118 147 108 152 101 154 C98 151 99 147 103 145 C114 138 123 128 126 114 Z'
armf='M115 100 C105 108 95 120 91 133 C89 141 91 149 97 154 C101 153 102 150 100 146 C99 136 107 126 119 116 Z'
def svg(simple=False):
    return f'''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 256 256" width="256" height="256"><defs>
<linearGradient id="a" x1="128" y1="112" x2="236" y2="24" gradientUnits="userSpaceOnUse"><stop offset="0" stop-color="#1F5558"/><stop offset=".5" stop-color="#4F877F"/><stop offset=".82" stop-color="#A9B98F"/><stop offset="1" stop-color="#EDBE7A"/></linearGradient>
<linearGradient id="b" x1="128" y1="112" x2="20" y2="34" gradientUnits="userSpaceOnUse"><stop offset="0" stop-color="#1F5558"/><stop offset=".5" stop-color="#4F877F"/><stop offset=".82" stop-color="#A9B98F"/><stop offset="1" stop-color="#EDBE7A"/></linearGradient>
<linearGradient id="c" x1="138" y1="114" x2="232" y2="168" gradientUnits="userSpaceOnUse"><stop offset="0" stop-color="#2A6464"/><stop offset="1" stop-color="#8FB0A0"/></linearGradient>
<linearGradient id="d" x1="120" y1="114" x2="26" y2="166" gradientUnits="userSpaceOnUse"><stop offset="0" stop-color="#2A6464"/><stop offset="1" stop-color="#8FB0A0"/></linearGradient>
<linearGradient id="s1" x1="136" y1="130" x2="186" y2="240" gradientUnits="userSpaceOnUse"><stop offset="0" stop-color="#FBF7EC"/><stop offset="1" stop-color="#B9CFB6"/></linearGradient>
<linearGradient id="s2" x1="136" y1="130" x2="186" y2="240" gradientUnits="userSpaceOnUse"><stop offset="0" stop-color="#C9DAC2"/><stop offset="1" stop-color="#7FA695"/></linearGradient>
<linearGradient id="s3" x1="136" y1="130" x2="186" y2="240" gradientUnits="userSpaceOnUse"><stop offset="0" stop-color="#B7CDB5"/><stop offset="1" stop-color="#639087"/></linearGradient>
<linearGradient id="s4" x1="136" y1="130" x2="186" y2="240" gradientUnits="userSpaceOnUse"><stop offset="0" stop-color="#8FB09F"/><stop offset="1" stop-color="#3F7672"/></linearGradient>
</defs>
{wing(R2,'c',2)}{wing(L2,'d',2)}{wing(L1,'b')}{wing(R1,'a')}
{NIM}
<path d="{armb}" fill="#E9CDAE"/>
{''.join(wing(l,n,1.7) for l,n in S)}
<path d="{bodice}" fill="#FBF7EC"/>
<path d="{neck}" fill="#EFD2B4"/><path d="{hair}" fill="#6E3226"/><path d="M121 52 C131 50 142 55 149 66 C156 76 162 86 169 98 C160 90 150 76 140 66 C134 60 127 56 116 55 Z" fill="#A65A3C" opacity=".8"/><path d="{face}" fill="#F8E3CB"/>
<path d="M104 79 C106 67 116 61 126 65 C119 67 110 70 104 79 Z" fill="#6E3226"/>
<path d="{armf}" fill="#FAEAD6"/>
{LIGHT}</svg>'''
def rings(x,y,rs,col): return ''.join(f'<circle cx="{x}" cy="{y}" r="{r}" fill="{col}" opacity="{o}"/>' for r,o in rs)
NIM=rings(123,75,[(33,.5)],'#FFE9C2')+'<circle cx="123" cy="75" r="33" fill="none" stroke="#E3A850" stroke-width="%s"/>'%2.8
n=14
LIGHT=rings(97,158,[(8+(30*(n-k)/n),round(.022+.018*k/2,3)) for k in range(n)],'#EFA94A')+'<circle cx="97" cy="158" r="%s" fill="#EFA94A"/><circle cx="97" cy="158" r="%s" fill="#FFF6DC"/>'%(9.6,7)
if PALE: LIGHT=''
out=svg()
open(f'fae-{KIND}.svg','w').write(out)
