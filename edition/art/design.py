"""What the Dream menu and the achievements are drawn with, out of the PC version's own pictures and letters: for dream_screen.py"""
import base64, math, os, re, struct, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [HERE, os.path.join(HERE, '..'), os.path.join(HERE, '..', 'hd')]; import ipk, paths
H=os.path.join(paths.WORK,'art','dream'); T=H+'/tex/'; os.makedirs(T,exist_ok=True); EDGE,FF,PC=paths.EDGE,paths.FFMPEG,paths.BUNDLE; ix=ipk.index(PC)[0]
used={}
def b64(f): return 'data:image/png;base64,'+base64.b64encode(open(f,'rb').read()).decode()
def tex(n):
    """a picture of the PC version: its number, size and file"""
    if n not in used:
        f=T+n+'.png'
        if n=='font': k='itf_cooked/pc/misc/fonts/font02_0.tga.ckd'
        else: k=[k for k in ix if k.endswith(('/'+n+'.tga.ckd','/'+n+'.png.ckd'))][0]
        with open(T+n+'.dds','wb') as o: o.write(ipk.read(PC,ix[k]))
        subprocess.run([FF,'-v','error','-y','-i',T+n+'.dds','-vf','format=rgba'+(',lutrgb=r=255:g=255:b=255' if n=='font' else ''),'-frames:v','1','-update','1',f],check=True); os.remove(T+n+'.dds')
        w,h=struct.unpack('>II',open(f,'rb').read(24)[16:]); used[n]=('t%d'%len(used),w,h,f)
    return used[n]
def crop(n,x0,y0,x1,y1,cx,cy,size,rot=0,flip=0,extra='',px=0):
    """part of a picture (in contact-sheet units: the longest side is 400), its longest side = size, middle at cx,cy"""
    i,w,h,_=tex(n); k=1 if px else max(w,h)/400; x0,y0,x1,y1=[v*k for v in(x0,y0,x1,y1)]; a,b=x1-x0,y1-y0; s=size/max(a,b)
    return '<g transform="translate(%g,%g) rotate(%g) scale(%g,1)" %s><svg x="%g" y="%g" width="%g" height="%g" viewBox="%g %g %g %g"><use href="#%s"/></svg></g>'%(cx,cy,rot,-1 if flip else 1,extra,-a*s/2,-b*s/2,a*s,b*s,x0,y0,a,b,i)
G={}
for l in ipk.read(PC,ix['misc/fonts/font02.fnt']).decode('latin1').splitlines():
    if l.startswith('char '):
        d={k:int(v) for k,v in re.findall(r'(\w+)=(-?\d+)',l)}; G[chr(d['id'])]=d
cols=set()
def write(s,x,y,size,c='#ffffff',edge=None,at=0,mx=0):
    z=size/62; tw=sum((G[q]['xadvance']+2) for q in s if q in G)*z
    if mx and tw>mx: y+=size*(1-mx/tw)/2; z*=mx/tw; tw=mx
    i=tex('font')[0]; q=(x-tw*at)/z; o=''
    for ch in s:
        d=G.get(ch)
        if not d: print('no letter',ch); continue
        if d['width']: o+='<svg x="%g" y="%g" width="%d" height="%d" viewBox="%d %d %d %d"><use href="#%s"/></svg>'%(q+d['xoffset'],y/z+d['yoffset']-G['H']['yoffset'],d['width'],d['height'],d['x'],d['y'],d['width'],d['height'],i)
        q+=d['xadvance']+2
    cols.add((c,edge)); return '<g transform="scale(%g)" filter="url(#w%s%s)">%s</g>'%(z,c[1:],(edge or '')[1:],o)
def plate(x,y,w,h,fill,seed=0,edge='#1a0808',sw=3):
    j=[3,-2,4,1,-3,2,5,-1,3,-4,2,1];k=lambda i:j[(i+seed)%12]
    p=[(x+k(0),y+k(1)),(x+w*.35,y+k(2)-2),(x+w*.36,y+k(3)+2),(x+w+k(4),y+k(5)),(x+w-1,y+h*.55),(x+w-5,y+h*.57),(x+w+k(6)-2,y+h+k(7)),(x+w*.7,y+h+2),(x+w*.69,y+h-2+k(3)),(x+k(8),y+h+k(9)/2),(x+2,y+h*.4),(x-2,y+h*.38)]
    s=' '.join('%g,%g'%q for q in p)
    return '<polygon points="%s" transform="translate(4,6)" opacity=".35"/><polygon points="%s" fill="%s" stroke="%s" stroke-width="%g" stroke-linejoin="round"/>'%(s,s,fill,edge,sw)
# ---- what is on the badges, in a circle of 100 round 0,0
bub=lambda x=0,y=0,s=100:crop('bubble_costum',5,5,392,392,x,y,s)
gem=lambda x,y,s,r=0:crop('skullteeth_icon',0,0,185,390,x,y,s,r)
el=lambda x,y,s,r=0:crop('gpe_icons',5,5,195,192,x,y,s,r)
lum=lambda x,y,s,r=0:crop('lums_a1',320,66,436,214,x,y,s,r,px=1) if 0 else crop('lums_a2',320,66,436,212,x,y,s,r,px=1)
king=lambda x,y,s,r=0:'<ellipse cx="%g" cy="%g" rx="%g" ry="%g" fill="#5a1a10"/>'%(x+s*.02,y+s*.2,s*.17,s*.13)+'<g filter="url(#noglow)">%s</g>'%crop('lums_a1',320,4,446,212,x,y,s,r,px=1)
def L(x,y,s,r=0): return '<ellipse cx="%g" cy="%g" rx="%g" ry="%g" fill="#5a1a10"/>'%(x+s*.02,y+s*.09,s*.24,s*.19)+'<g filter="url(#noglow)">%s</g>'%lum(x,y,s,r)
cup=lambda x,y,s,r=0:crop('cup_a',15,10,382,392,x,y,s,r)
watch=lambda x,y,s,r=0:crop('timeattack_a',99,152,238,316,x,y,s,r)
chest=lambda x,y,s:crop('gpe_icons',203,3,398,190,x,y,s)
med=lambda n,x,y,s:crop('worldselection_a',*((8,8,195,192) if n==6 else (208,8,395,192)),x,y,s)
ray=lambda x,y,s,f=0,c='a1':crop('ui_bar_rayman_'+c,90,120,315,385,x,y,s,0,f)
glo=lambda x,y,s,f=0:crop('ui_bar_globox_a1',50,105,345,372,x,y,s,0,f)
tee=lambda x,y,s,f=0,c='a1':crop('ui_bar_teensy_'+c,105,170,375,375,x,y,s,0,f)
plant=crop('bossplant_worldmap',8,143,190,398,0,2,104)
bird=crop('bossmusic_worldmap',132,115,365,352,0,2,92)+crop('bossmusic_worldmap',165,68,222,120,-2,-14,26)
drag=crop('dragon',118,0,399,196,2,4,98)+crop('dragon_food',228,195,292,248,-2,-6,34)
murr=crop('dragon_ocean',5,112,240,258,4,23,84)+crop('dragon_ocean',3,3,220,116,2,-18,92)
hat=crop('talkinghat_a',2,2,165,196,-4,0,92,-10)+crop('talkinghat_a',190,125,280,180,30,30,34,-30)
mama=crop('mamaeyes',208,212,372,376,-17,-8,56)+crop('mamaeyes',218,60,320,162,24,2,44)+crop('mama_a',50,270,0,0,0,0,1) if 0 else crop('mama_a',255,0,330,90,0,-25,64,0)+crop('mamaeyes',208,212,372,376,-18,8,54)+crop('mamaeyes',218,60,320,162,25,12,44)
fist=lambda x,y,s,r=0,f=0:crop('rayman_e1',222,288,262,328,x,y,s,r,f)
fish=lambda i,x,y,s,f=0:crop('baby_piranhas_texture',15+100*i,10,75+100*i,62,x,y,s,0,f)
wing='<path d="M-46,-8 q22,-22 40,-2 q-22,16 -40,2 Z M46,-8 q-22,-22 -40,-2 q22,16 40,2 Z" fill="#e0ef9a" stroke="#6f8a1e" stroke-width="2.5" opacity=".95"/>'
flag=crop('flagtimer_a',10,2,164,212,0,0,92)
def num(s,c='#ffffff',size=26): return write(s,30,14,size,c,'#5a0000',.5)
STORY,ELEC,GEM,LUMS,FAST,BRAWL,MOVE,CO='#2e9e5b','#c0389a','#8e2030','#d98a12','#2877c9','#d8481f','#1d9a94','#6a4bc4'
A=[ # colour and picture, in the order of award_texts.py
 (STORY,ray(-2,-3,92)), # Good Morning!
 (STORY,plant), # Poor Daisy
 ('#d9772a',bird), # The Bird Has Flown
 ('#e0527a',drag), # Heartburn
 ('#2673b8',murr), # No Biting!
 ('#4c3aa8',hat), # Trick Revealed
 ('#5a6aa8','<path d="M-46,-24 H-18 M-44,-2 H-26 M-46,20 H-20" stroke="#fff" stroke-width="5" stroke-linecap="round" opacity=".8"/>'+ray(8,0,86)), # Just in Time
 ('#8a2a5c',mama), # Say Hi to Mama
 (ELEC,crop('cage_a',0,0,247,208,0,2,88)+el(-5,8,42)), # Open Up!
 (ELEC,el(0,0,86)), # Pink Company
 (ELEC,el(-22,10,50,-10)+el(24,12,48,12)+el(0,-16,56)), # Half the World Is Pink
 (ELEC,med(6,0,0,88)+el(0,0,38)), # All Free!
 (GEM,chest(0,2,88)), # Gotcha!
 (GEM,gem(-22,4,66,-14)+gem(22,4,66,14)+gem(0,-2,84)), # Full Set of Teeth
 (LUMS,L(0,-4,92)), # Pocket Money
 (LUMS,L(-24,12,56,-10)+L(24,12,56,10)+L(0,-14,66)), # Lum Millionaire
 (LUMS,king(-2,-6,104)), # Royal Visit
 (LUMS,med(3,0,0,88)), # First Medallion
 (LUMS,med(3,-20,12,58)+med(3,22,12,58)+med(6,0,-12,66)), # Medal Cabinet
 (FAST,watch(0,-3,90)), # Against the Clock
 (FAST,cup(-23,8,58)+cup(23,8,58)+cup(0,-3,76)), # Row of Trophies
 (FAST,cup(0,0,92)), # Lightning Fast
 (FAST,flag), # Red Flag
 (BRAWL,bub(0,0,90)+''.join('<path d="M%g,%g L%g,%g" stroke="#fff" stroke-width="5" stroke-linecap="round"/>'%(36*math.cos(q),36*math.sin(q),47*math.cos(q),47*math.sin(q)) for q in [k*math.pi/5+.3 for k in range(10)])+crop('darkbird_a',27,2,113,92,0,6,54)+crop('darkbird_a',117,74,168,90,-2,2,30)+crop('darkbird_a',118,45,158,73,-6,16,24)+crop('darkbird_a',3,100,102,167,0,-18,52)), # Pop!
 (BRAWL,bub(-22,10,54)+bub(24,14,46)+bub(4,-18,54)), # Bubble Bath
 (BRAWL,bub(-20,-20,44)+bub(20,-20,44)+bub(-20,20,44)+bub(20,20,44)), # Four in a Row
 (BRAWL,crop('shootermoskitodeath',2,2,330,330,0,0,88)+fish(0,2,6,40)), # Vacuum Cleaner
 (MOVE,crop('heart_a',0,3,285,218,0,2,84)), # Not a Scratch
 (MOVE,ray(0,10,74)+'<ellipse cx="-4" cy="-26" rx="44" ry="11" fill="#f39a1d" opacity=".55"/><ellipse cx="-4" cy="-26" rx="44" ry="11" fill="none" stroke="#ffd27a" stroke-width="3" stroke-dasharray="34 14"/>'), # Flying Hair
 (MOVE,'<path d="M-46,-22 H-14 M-44,2 H-24 M-46,24 H-18" stroke="#fff" stroke-width="5" stroke-linecap="round" opacity=".8"/>'+crop('rayman_c1',200,192,260,268,-6,-6,50,-14)+crop('rayman_c1',200,192,260,268,20,16,54,18)), # Marathon
 (MOVE,fish(0,-16,-16,48)+fish(1,18,4,48)+fish(2,-14,24,44)), # Piranhas? Where?
 (MOVE,bub(0,0,92)+ray(-2,2,54,0)), # Ouch. Again.
 (CO,ray(-22,2,60)+glo(22,8,56,1)), # Off Together
 (CO,tee(-24,-16,50)+glo(22,-14,46,1)+ray(-18,20,50)+ray(24,22,48,1,'a3')), # Home Together
 (CO,fist(-12,4,62,0)+glo(26,0,46,1)), # Oops, Sorry!
 (CO,ray(0,-2,92,0,'a3'))] # New Outfit
assert len(A)==36,len(A)
GOLD='worldselection_a'
def mix(c,k): v=[int(c[i:i+2],16) for i in(1,3,5)]; return '#%02x%02x%02x'%tuple(int(max(0,min(255,q*k if k<1 else q+(255-q)*(k-1)))) for q in v)
cl=[0]
def badge(i,x,y,d,done,sel=0):
    c,art=A[i]; ok=done; cl[0]+=1; k='b%d'%cl[0]; s=d/118
    o='<g transform="translate(%g,%g) scale(%g)">'%(x,y,s)
    if sel: o+='<circle r="80" fill="url(#halo)"/>'
    o+='<ellipse cx="4" cy="8" rx="60" ry="60" opacity=".3"/>'
    ring=crop('worldselection_a',207,207,396,393,0,0,122,rot=(i*47)%360)
    o+=ring if ok else '<g filter="url(#dark)">%s</g>'%ring
    o+='<radialGradient id="g%s" cy=".35"><stop stop-color="%s"/><stop offset="1" stop-color="%s"/></radialGradient><clipPath id="%s"><circle r="48"/></clipPath>'%(k,mix(c,1.45) if ok else '#54666a',mix(c,.72) if ok else '#2a383c',k)
    o+='<circle r="48" fill="url(#g%s)" stroke="%s" stroke-width="3"/>'%(k,'#7a4208' if ok else '#1c2628')
    if ok: o+='<g clip-path="url(#%s)" opacity=".16">%s</g>'%(k,''.join('<path d="M0,0 L%g,%g L%g,%g Z" fill="#fff"/>'%(90*math.cos(a),90*math.sin(a),90*math.cos(a+.3),90*math.sin(a+.3)) for a in[q*math.pi/5 for q in range(10)]))
    a='<g transform="scale(.98)" filter="url(#%s)">%s</g>'%('art' if ok else 'sil',art)
    o+='<clipPath id="c%s"><path d="M-70,-90 H70 V10 L46,14 A48,48 0 0 1 -46,14 L-70,10 Z"/></clipPath><g clip-path="url(#c%s)">%s</g>'%(k,k,a)
    if not ok: o+=crop('node_a',290,75,334,117,34,34,38)
    return o+'</g>'
def bar(x,y,w,h,f): return '<rect x="%g" y="%g" width="%g" height="%g" rx="%g" fill="#5b3a1c"/>'%(x,y,w,h,h/2)+('<rect x="%g" y="%g" width="%g" height="%g" rx="%g" fill="url(#gold)"/>'%(x+3,y+3,max(h-6,(w-6)*f),h-6,h/2-3) if f>0 else '')
def back(W,Hh):
    s=Hh/480; o='<rect width="%d" height="%d" fill="url(#sky)"/><g transform="scale(%g)"><g fill="#fff" opacity=".09"><path d="M300,-20 L390,-20 L250,480 L60,480 Z"/><path d="M460,-20 L500,-20 L460,480 L370,480 Z"/><path d="M600,-20 L690,-20 L800,480 L620,480 Z"/></g>'%(W,Hh,s)
    return o+'<g filter="url(#sh1)">%s%s%s</g><g filter="url(#sh2)">%s%s</g></g>'%(crop('mushroom1_roughs',0,0,400,400,385,285,230),crop('tree',0,0,400,400,650,250,260),crop('tree',0,0,400,400,165,275,250,0,1),crop('plant2',0,0,400,400,40,370,250),crop('plant2',0,0,400,400,815,370,250,0,1))
DARK='#7a2a00'; EDGEC='#5a0000'
def out(name,W,Hh,body,z=1,bg=None):
    f=''
    for c,e in cols:
        v=[int(c[i:i+2],16)/255 for i in(1,3,5)]; f+='<filter id="w%s%s" x="-3%%" y="-25%%" width="106%%" height="150%%" color-interpolation-filters="sRGB">'%(c[1:],(e or '')[1:])
        f+='<feColorMatrix in="SourceGraphic" values="0 0 0 0 %g 0 0 0 0 %g 0 0 0 0 %g 0 0 0 1 0" result="t"/>'%tuple(v)
        if e: f+='<feMorphology in="SourceAlpha" operator="dilate" radius="6"/><feGaussianBlur stdDeviation="1"/><feComponentTransfer result="s"><feFuncA type="linear" slope="6" intercept="-2"/></feComponentTransfer><feFlood flood-color="%s"/><feComposite in2="s" operator="in" result="o"/><feMerge><feMergeNode in="o"/><feMergeNode in="t"/></feMerge>'%e
        f+='</filter>'
    f+='<filter id="noglow" color-interpolation-filters="sRGB"><feComponentTransfer><feFuncA type="linear" slope="1.65" intercept="-.65"/></feComponentTransfer></filter>'
    f+='<filter id="art" x="-20%" y="-20%" width="140%" height="140%" color-interpolation-filters="sRGB"><feDropShadow dx="1.5" dy="3" stdDeviation="1.5" flood-color="#000" flood-opacity=".45"/></filter>'
    f+='<filter id="sil" color-interpolation-filters="sRGB"><feColorMatrix values=".12 .12 .06 0 .05 .13 .13 .07 0 .07 .13 .14 .08 0 .08 0 0 0 1 0"/></filter>'
    f+='<filter id="dark" color-interpolation-filters="sRGB"><feColorMatrix values=".16 .2 .05 0 .08 .17 .22 .05 0 .11 .17 .22 .05 0 .12 0 0 0 1 0"/></filter>'
    for n,c in(('sh1','#1c7a6a'),('sh2','#0d4a45')): v=[int(c[i:i+2],16)/255 for i in(1,3,5)]; f+='<filter id="%s" x="-20%%" y="-20%%" width="140%%" height="140%%" color-interpolation-filters="sRGB"><feColorMatrix values="0 0 0 0 %g 0 0 0 0 %g 0 0 0 0 %g 0 0 0 1 0"/></filter>'%((n,)+tuple(v))
    f+='<radialGradient id="halo"><stop offset=".45" stop-color="#fff07a" stop-opacity=".95"/><stop offset="1" stop-color="#ffd21f" stop-opacity="0"/></radialGradient><linearGradient id="sky" x2="0" y2="1"><stop stop-color="#0c6a63"/><stop offset=".55" stop-color="#2fa585"/><stop offset="1" stop-color="#14635a"/></linearGradient><linearGradient id="gold" x2="0" y2="1"><stop stop-color="#fff07a"/><stop offset="1" stop-color="#f7a800"/></linearGradient>'
    im=''.join('<image id="%s" width="%d" height="%d" href="%s"/>'%(i,w,h,b64(p)) for i,w,h,p in used.values())
    if bg: im+='<image id="shot" width="%d" height="%d" preserveAspectRatio="xMidYMid slice" href="%s"/>'%(W,Hh,b64(bg)); body='<use href="#shot"/>'+body
    p=H+'/'+name
    open(p+'.html','w',encoding='utf-8').write('<meta charset=utf-8><body style="margin:0;overflow:hidden;background:#17262a"><svg width="%d" height="%d"><defs>%s%s</defs>%s</svg>'%(W,Hh,im,f,body))
    subprocess.run([EDGE,'--headless=new','--disable-gpu','--hide-scrollbars','--force-device-scale-factor=%g'%z,'--window-size=%d,%d'%(W,Hh),'--user-data-dir='+H+'/edge','--screenshot='+p+'.png','file:///'+(p+'.html').replace('\\','/').replace(' ','%20')],check=True,capture_output=True,timeout=120); print(p+'.png')
