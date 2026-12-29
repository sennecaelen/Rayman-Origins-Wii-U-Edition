"""The pictures and colours of the menus: for dream_screen.py"""
import design as D
from design import *
E_=D.EDGEC; Y='#ffd21f'; CR='#f4e6c0'; BR='#9c5a20'; OR='#ffb52e'
def light(x,y,w,h): return '<radialGradient id="spot"><stop stop-color="#fff07a" stop-opacity=".55"/><stop offset="1" stop-color="#fff07a" stop-opacity="0"/></radialGradient><ellipse cx="%g" cy="%g" rx="%g" ry="%g" fill="url(#spot)"/><ellipse cx="%g" cy="%g" rx="%g" ry="%g" opacity=".35"/>'%(x,y-h*.45,w*.8,h*.7,x,y,w*.55,w*.09)
def pro(x,y,s): # a controller
    return '<g transform="translate(%g,%g) scale(%g)"><path d="M-40,-26 Q0,-36 40,-26 Q56,-20 60,20 Q62,42 48,42 Q38,42 28,22 H-28 Q-38,42 -48,42 Q-62,42 -60,20 Q-56,-20 -40,-26 Z" fill="#fff" stroke="#3a1a10" stroke-width="5"/><circle cx="-32" cy="-8" r="10" fill="#3a1a10"/><circle cx="32" cy="-8" r="10" fill="#3a1a10"/><circle cx="-13" cy="8" r="6" fill="#3a1a10"/><circle cx="13" cy="8" r="6" fill="#3a1a10"/></g>'%(x,y,s)
def globe(x,y,s): return '<g transform="translate(%g,%g) scale(%g)" fill="none" stroke="#3a1a10" stroke-width="5"><circle r="40" fill="#7fd3f0"/><ellipse rx="17" ry="40"/><path d="M-40,0 H40 M-34,-20 H34 M-34,20 H34"/></g>'%(x,y,s)
def flags(x,y,s): return '<g transform="translate(%g,%g) scale(%g)"><path d="M-46,-32 H46 V20 H2 L-18,42 V20 H-46 Z" fill="#fff" stroke="#3a1a10" stroke-width="5" stroke-linejoin="round"/>%s</g>'%(x,y,s,write('A',-20,-22,34,'#d8481f',None,.5)+write('é',20,-22,34,'#2877c9',None,.5))
heads=lambda x,y,s:glo(x+s*.27,y-s*.05,s*.62,1)+ray(x-s*.22,y+s*.03,s*.68)
def key(t,x,y,s=1): w=max(34,15*len(t)+18); return '<g transform="translate(%g,%g) scale(%g)"><rect x="%g" y="-17" width="%g" height="34" rx="17" fill="#fff" stroke="#3a1a10" stroke-width="3"/>%s</g>'%(x,y,s,-w/2,w,write(t,0,-10,20,'#7a2a00',None,.5))
PIC={'Voortgang':lambda x,y,s:med(6,x-s*.12,y+s*.06,s*.8)+el(x+s*.3,y-s*.16,s*.46,10),'Achievements':lambda x,y,s:cup(x,y,s*.95),'Spelers':heads,'Besturing':lambda x,y,s:pro(x,y,s/130),'Taal':lambda x,y,s:flags(x,y,s/108),'Online':lambda x,y,s:globe(x,y,s/96),'Spelen':lambda x,y,s:ray(x,y,s),'Opties':lambda x,y,s:pro(x,y,s/130)}
COL={'Voortgang':'#c0389a','Achievements':'#d98a12','Spelers':'#2877c9','Besturing':'#d8481f','Taal':'#1d9a94','Online':'#5a4bb4','Spelen':'#d8481f','Opties':'#1d9a94'}
# of the online screens
C4=['#d8481f','#2877c9','#2e9e5b','#8a4bc4']; GR='#2e8b2e'; RED='#730000'; GREY='#8a7a66'
def bars(x,y,n,s=1): # connection, 0-3
    c={3:'#37b24d',2:'#f2a81d',1:'#e03a1c',0:'#8a7a66'}[n]
    return '<g transform="translate(%g,%g) scale(%g)">'%(x,y,s)+''.join('<rect x="%g" y="%g" width="7" height="%g" rx="2.5" fill="%s" stroke="#1a0808" stroke-width="2"/>'%(i*10,-(8+7*i),8+7*i,c if i<n else '#d8cba8') for i in range(3))+'</g>'
def dot(x,y,c): return '<circle cx="%g" cy="%g" r="8" fill="%s" stroke="#1a0808" stroke-width="2.5"/>'%(x,y,c)
def bubble(x,y,art): return '<g transform="translate(%g,%g)"><path d="M-46,-40 H46 Q58,-40 58,-28 V16 Q58,28 46,28 H8 L-8,50 L-10,28 H-46 Q-58,28 -58,16 V-28 Q-58,-40 -46,-40 Z" fill="#fff" stroke="#1a0808" stroke-width="4"/>%s</g>'%(x,y,art)
