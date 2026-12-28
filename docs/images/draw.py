import numpy as np, subprocess, sys, os
sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__)),'../../prototype'))
from gates import Gates, FREE, TOGETHER, COUNTER
T,O=sys.argv[1:3]
C=dict(G='#8a5cd6',t1='#8a5cd6',t2='#8a5cd6',t3='#8a5cd6',Y='#257de0',X1='#f47230',X2='#00b894',X3='#f2a600')
G='#8a5cd6'; GL='#dccdf5'
IPS,DS,GS=1,24,6  # prototype seeds for the gate pictures
INK,SEC,GRID,AX='#191919','#666666','#e7e7e7','#c2c2c2'
def esc(s): return s.replace('&','&amp;').replace('<','&lt;')
def tx(x,y,s,size=15,fill=INK,a='start',w=400): return f'<text x="{x}" y="{y}" font-size="{size}" fill="{fill}" text-anchor="{a}" font-weight="{w}">{esc(s)}</text>'
def ln(x1,y1,x2,y2,c=GRID,w=1,d=''): return f'<line x1="{x1}" y1="{y1}" x2="{x2}" y2="{y2}" stroke="{c}" stroke-width="{w}" stroke-dasharray="{d}"/>'
def rc(x,y,w,h,f,o=1,r=0,s='none'): return f'<rect x="{x}" y="{y}" width="{w}" height="{h}" fill="{f}" fill-opacity="{o}" rx="{r}" stroke="{s}"/>'
def pl(xs,ys,c,w=2.5,d='',o=1): return f'<polyline points="{" ".join(f"{a:.1f},{b:.1f}" for a,b in zip(xs,ys))}" fill="none" stroke="{c}" stroke-width="{w}" stroke-dasharray="{d}" stroke-opacity="{o}" stroke-linejoin="round"/>'
def ci(x,y,r,f='#fff',s=INK,w=1.5): return f'<circle cx="{x}" cy="{y}" r="{r}" fill="{f}" stroke="{s}" stroke-width="{w}"/>'
def save(name,W,H,b):
    svg=f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}" font-family="Roboto, DejaVu Sans, sans-serif">{rc(0,0,W,H,"#ffffff")}{"".join(b)}</svg>'
    h=f'{T}/{name}.html'; open(h,'w').write(f'<!doctype html><meta charset=utf-8><style>body{{margin:0}}svg{{display:block}}</style>{svg}')
    subprocess.run(['google-chrome','--headless=new','--disable-gpu','--hide-scrollbars',f'--window-size={W},{H}','--force-device-scale-factor=2',f'--screenshot={O}/{name}.png','file://'+h],stderr=subprocess.DEVNULL,stdout=subprocess.DEVNULL,check=True)
def title(t,s): return [tx(40,44,t,24,w=700),tx(40,70,s,15,SEC)]
sm=lambda v,n:np.convolve(np.pad(v,n,mode='edge'),np.ones(n)/n,'same')[n:-n]

# 1. panel
b=title('Panel map','Knob, button and jack positions from the Marbles v70 panel file. Left half: the gate densities, top to bottom. Right half: the CV channels, top to bottom. Purple = gates; other colours = the four CVs.')
ox,oy=330,-10
P=lambda x,y:(ox+x,oy+y)
b.append(rc(ox,oy+110,900,1060,'#fafafa',r=10,s=AX))
def knob(x,y,r,col,name,sub):
    X,Y=P(x,y); f=col or '#fff'
    b.append(ci(X,Y,r,f if col else '#fff',INK,2)); b.append(ln(X,Y-r+4,X,Y-r*0.4,INK,4))
    b.append(tx(X,Y+r+20,name,16,a='middle',w=700)); b.append(tx(X,Y+r+38,sub,13,SEC,'middle'))
for (x,y,r,k,n) in [(449,218,42,'Y','DEJA VU'),(668,346,72,'X1','SPREAD'),(805,574,42,'X2','BIAS'),(588,725,42,'X3','STEPS')]: knob(x,y,r,C[k],n,f'channel {k}')
knob(230,346,72,GL,'RATE','density of t1'); knob(449,503,42,None,'LENGTH','loop window, beats')
knob(93,574,42,GL,'BIAS','density of t2'); knob(310,725,42,GL,'JITTER','density of t3')
def btn(x,y,r,led,n,lit=False):
    X,Y=P(x,y); b.append(ci(X,Y,r,'#d9f2dc' if lit else '#e9e9e9'));
    if led: b.append(ci(*P(*led),7,'#fff'))
    b.append(tx(X,Y+6,n,16,a='middle',w=700))
X,Y=P(162,174); b+=[ci(X,Y,30,INK),tx(X,Y+6,'REC',15,'#fff','middle',700)]
btn(736,174,30,None,'2')
btn(68,381,22,(68,325),'3');btn(831,381,22,(831,325),'4');btn(262,587,22,(262,540),'5');btn(637,587,22,(637,540),'6')
X,Y=P(449,662); b+=[ci(X,Y,28,'#e9e9e9'),tx(X,Y+6,'CLR',14,a='middle',w=700),ci(*P(449,712),7,'#0aac23')]
for x,n,k in [(93,'CLOCK',None),(212,'RATE','G'),(331,'JITTER','G'),(449,'DEJA VU','Y'),(568,'STEPS','X3'),(687,'SPREAD','X1'),(805,'RESET',None)]:
    X,Y=P(x,950); b+=[ci(X,Y,28,'#fff',C.get(k,INK),5 if k else 1.5),ci(X,Y,12,'#777'),tx(X,Y-38,n,13,SEC,'middle')]
for x,k in [(93,'G'),(805,'X2')]:
    X,Y=P(x,806); b+=[ci(X,Y,28,'#fff',C[k],5),ci(X,Y,12,'#777'),tx(X,Y-38,'BIAS',13,SEC,'middle')]
b.append(rc(ox+38,oy+1010,824,142,'#4a4a4a',r=8))
for x,n in zip([93,212,331,449,568,687,805],['t1','t2','t3','Y','X1','X2','X3']):
    X,Y=P(x,1100); b+=[ci(X,Y,28,'#fff',C.get(n,'#fff'),6),ci(X,Y,12,'#777'),tx(X,Y-42,n,18,'#fff','middle',700)]
def note(x,y,h,*l,sw=None):
    y-=90
    if sw: b.append(rc(x,y-13,14,14,sw,r=3))
    b.append(tx(x+(22 if sw else 0),y,h,16,w=700))
    for i,s in enumerate(l): b.append(tx(x,y+21+i*19,s,14,SEC))
note(36,240,'1  REC','Hold: record while held,','up to 4 bars','Tap: arm, tap to close','Hold 1 + tap 2: undo take','or overdub','Hold 1 + tap centre:','clear the last channel')
note(36,440,'3  PAIRING','Hold + density knob:','choose the gate','Hold + CV knob: right =','connect, left = disconnect','Paired CV: steps on its hits')
note(36,650,'5  TEMPO','Hold + LENGTH: tempo,','used without a clock','Tap: nothing')
note(36,1025,'CLOCK','16ths, from Kairos OUT4')
note(36,1085,'t1  t2  t3','Three equal gate channels,','patterns of up to 32 steps')
note(1262,240,'2  OVERDUB','Hold + CV knob: write the','knob into its loop','The length stays','Tap: nothing')
note(1262,440,'4  PATTERN LENGTH','Hold + density knob:','1 to 32 steps','Hold 3 + 4: save takes')
note(1262,650,'6  RANGE','0-2V, 0-5V, ±5V','as printed','Hold + channel knob:','depth of that channel')
note(1262,830,'CLEAR (centre)','Hold + CV knob: clear','that channel','Hold 1 s and let go: freeze','or unfreeze the gates','Light off = frozen')
note(1262,1025,'RESET','Right CLOCK jack,','from Kairos GATE OUT')
save('1-panel',1560,1180,b)

# gesture data (illustrative)
def gest(p): return np.clip(0.18+0.62*np.sin(np.pi*np.clip(p/.55,0,1))**1.4+0.35*np.exp(-((p-.82)/.07)**2),0,1)

# 2. recording
W,H=1400,720; b=title('Recording a take, including holding still','Illustrative. Hold button 1 (REC), turn one knob, release. The loop closes on the beat.')
L,R=190,1360; bw=(R-L)/16; x=lambda t:L+t*bw
top,bot=110,650
for i in range(17): b.append(ln(x(i),top,x(i),bot,AX if i%4==0 else GRID,1))
for i in range(0,16): b.append(tx(x(i)+4,bot+22,f'{i//4+1}.{i%4+1}',13,SEC))
b.append(tx(L,bot+46,'bar.beat',13,SEC))
t=np.linspace(0,16,1600); kn=np.full_like(t,.25)
def seg(t0,t1,v0,v1):
    m=(t>=t0)&(t<t1); u=(t[m]-t0)/(t1-t0); kn[m]=v0+(v1-v0)*(.5-.5*np.cos(np.pi*u)); kn[t>=t1]=v1
seg(2.1,3.2,.25,.9);seg(4.9,5.9,.9,.4)
b+=[tx(40,150,'REC button',15,w=700),rc(x(1.2),130,(6.1-1.2)*bw,30,INK,r=4),tx(x(1.2)+12,151,'held',14,'#fff')]
b+=[rc(x(2),195,4*bw,420,'#0aac23',.07)]
yk=lambda v:330-v*110
b+=[tx(40,280,'Channel knob',15,w=700),pl(x(t),yk(kn),INK)]
b+=[tx(x(4),188,'take: 4 beats',14,SEC,'middle'),tx(x(3.95),200+13,'still, but recorded',14,INK,'middle')]
b[-1]=tx(x(4.05),yk(.9)+24,'still, but recorded',14,INK,'middle')
out=np.where(t<6,kn,0); 
for i in np.where(t>=6)[0]: out[i]=np.interp(2+((t[i]-2)%4),t,kn)
yo=lambda v:480-v*90+20
m=t<6
b+=[tx(40,460,'CV output',15,w=700),pl(x(t[m]),yo(out[m]),C['X1'],3,'5 5')]
for a in (6,10,14):
    m=(t>=a)&(t<min(a+4,16)); b.append(pl(x(t[m]),yo(out[m]),C['X1'],3)); b.append(tx(x(a)+6,yo(1)-6,'loop',14,SEC))
b+=[tx(x(.1),yo(.25)-10,'follows knob',14,SEC)]
b+=[tx(40,580,'REC light',15,w=700)]
for q in np.arange(1.2,2.0,.25): b.append(rc(x(q),566,8,18,'#0aac23',r=2))
b+=[rc(x(2.1),566,4*bw,18,'#0aac23',r=4),tx(x(1.2)-4,606,'armed, blinks',13,SEC,'middle'),tx(x(4.1),606,'recording, solid',13,SEC,'middle')]
b.append(ln(x(2.1),195,x(2.1),615,INK,1.5,'4 4')); b.append(tx(x(2.1)+8,372,'first movement starts the take',14))
save('2-recording',W,H,b)

# 3. overdub
W,H=1400,660; b=title('Button 2 writes the knob into the loop','Illustrative: four bars of a take of one bar. Hold button 2 and turn the knob. That part of the loop is replaced; its length stays.')
L,R=190,1360; bw=(R-L)/4; X=lambda t:L+t*bw
for i in range(17): b.append(ln(X(i/4),100,X(i/4),600,AX if i%4==0 else GRID))
for i in range(4): b.append(tx(X(i)+4,622,f'bar {i+1}',13,SEC))
t0,t1,t2=1.30,1.42,1.80   # button pressed, knob starts to move, button let go
q=np.linspace(0,1,1600,endpoint=False); g=gest(q)
t=np.linspace(0,4,6400,endpoint=False); p=t%1
kn=np.full_like(t,.3); m=(t>=t1)&(t<t1+.2); kn[m]=.3+.45*(.5-.5*np.cos(np.pi*(t[m]-t1)/.2)); kn[t>=t1+.2]=.75
old=np.interp(p,q,g,period=1)
w=np.clip((q-(t1-1))/.02,0,1)*np.clip(((t2-1)+.03-q)/.03,0,1)      # where the loop was written
new=g*(1-w)+np.interp(1+q,t,kn)*w
out=np.where(t<t2,np.interp(p,q,g*(1-np.clip((q-(t1-1))/.02,0,1))+np.interp(1+q,t,kn)*np.clip((q-(t1-1))/.02,0,1),period=1),np.interp(p,q,new,period=1))
out[t<t1]=old[t<t1]
b+=[rc(X(t1),108,(t2-t1)*bw,492,'#0aac23',.07)]
b+=[tx(40,137,'Button 2',15,w=700),rc(X(t0),118,(t2-t0)*bw,28,INK,r=4),tx(X(t0)-8,138,'held',14,SEC,'end')]
b+=[tx(40,187,'Light 2',15,w=700)]
for s in np.arange(t0,t1-.02,.04): b.append(rc(X(s),172,6,18,'#0aac23',r=2))
b+=[rc(X(t1),172,(t2-t1)*bw,18,'#0aac23',r=4),tx(X(t0)-6,186,'blinks',13,SEC,'end'),tx(X(t2)+8,186,'writing, solid',13,SEC)]
yk=lambda v:345-v*110
b+=[tx(40,290,'X1 knob',15,w=700),pl(X(t),yk(kn),INK)]
yo=lambda v:575-v*170
b+=[tx(40,480,'X1 output',15,w=700)]
for i in (1,2,3):
    m=(q>t1-1-.01)&(q<t2-1+.04); b.append(pl(X(i+q[m]),yo(g[m]),AX,1.5))
for i in range(4):
    m=(t>=i)&(t<i+1); b.append(pl(X(t[m]),yo(out[m]),C['X1'],3))
for s,n in ((t1,'the knob moves: writing starts'),(t2,'let go: the loop plays on, with the same length')):
    b.append(ln(X(s),108,X(s),600,INK,1.5,'4 4'))
b+=[tx(X(t1)-8,232,'the knob moves:',14,a='end'),tx(X(t1)-8,250,'writing starts',14,a='end')]
b+=[tx(X(t2)+8,232,'let go: the loop plays on,',14),tx(X(t2)+8,250,'with the same length',14)]
b+=[ln(L,646,L+24,646,AX,2),tx(L+32,651,'the loop as it was',14,SEC),ln(L+200,646,L+224,646,C['X1'],3),tx(L+232,651,'what plays',14,SEC)]
save('3-overdub',W,H,b)

# 4. variation
W,H=1400,740; b=title('Left alone, a take starts to wander','Simulated and sped up: the real build-up takes about 3 minutes. One channel, one-bar loop. Touching the knob brings the take back.')
L,R=150,1360; rng=np.random.default_rng(4)
N=24; tt=np.linspace(0,N,4800); q=tt%1; base=gest(q)*.8+.1
touch=16; def_amt=np.where(tt<2,0,np.clip((tt-2)/11,0,1)); amt=np.where(tt<touch,def_amt,np.clip((tt-touch-2)/11,0,1))
kx=np.arange(0,N+1,.25); kv=rng.uniform(-1,1,len(kx)); wob=sm(np.interp(tt,kx,kv),40)
o=np.clip(base+amt*wob*.3,0,1); X=lambda t:L+t*(R-L)/N
for i in range(0,N+1,4): b+=[ln(X(i),110,X(i),660,GRID)]+([tx(X(i),684,f'bar {i+1}',13,SEC)] if i<N else [])
yy=lambda v:340-v*200
b+=[tx(40,240,'CV output',15,w=700),pl(X(tt),yy(base),AX,1.5),pl(X(tt),yy(o),C['X1'],2.5)]
yv=lambda v:610-v*160
b+=[tx(40,540,'Variation',15,w=700),tx(L-8,yv(1)+5,'full',13,SEC,'end'),tx(L-8,yv(0)+5,'none',13,SEC,'end'),ln(L,yv(0),R,yv(0),AX),pl(X(tt),yv(amt),INK,2.5)]
b+=[ln(X(touch),110,X(touch),620,INK,1.5,'4 4'),tx(X(touch)+8,126,'knob touched: back to the take',14)]
b+=[tx(X(.1),126,'exact repeats',14,SEC),tx(X(4.6),yv(.75),'builds up at the speed set by JITTER',14,SEC)]
b[-1]=tx(X(1),yv(.95),'builds up slowly',14,SEC)
b+=[ln(L,718,L+24,718,C['X1'],3),tx(L+32,723,'output',14,SEC),ln(L+100,718,L+124,718,AX,2),tx(L+132,723,'recorded take',14,SEC)]
save('4-variation',W,H,b)

# gates, drawn from the prototype
def grid(b,x0,y0,cw,rows,h=30,gap=10,labels=True):
    for r_,(lab,cells) in enumerate(rows):
        y=y0+r_*(h+gap)
        b.append(tx(x0-14,y+h/2+6,lab,15,a='end',w=700))
        for s_ in range(32):
            x=x0+s_*cw+(s_//4)*4+(s_//16)*12
            f=cells.get(s_); b.append(rc(x,y,cw-4,h,f or '#f0f0f0',r=3))
    y=y0+len(rows)*(h+gap)+12
    if labels:
        for k in range(8): b.append(tx(x0+k*4*cw+k*4+(k//4)*12,y,f'{k//4+1}.{k%4+1}',13,SEC))
def setup(seed,groove,rel,dens):
    g=Gates(seed); g.groove=groove; g.link((0,1),rel)
    for i,k in enumerate(dens): g.set_density(i,k)
    return g

# 5. interplay
W,H=1400,720; b=title('Interplay: what a pair of channels does with each other','Output of the prototype, two bars. Same groove and densities each time; here t1 and t2 are the pair.')
for i,(h,sub,rel) in enumerate([('Together','t2 lands on every accent of t1 and fills in the rest itself',TOGETHER),('Counter','t1 and t2 never hit at the same time',COUNTER),('Independent','every channel minds its own business',FREE)]):
    g=setup(IPS,0,rel,(8,10,6)); y=112+i*200; c=[x.hits for x in g.channels]
    b+=[tx(40,y+6,h,18,w=700),tx(200,y+6,sub,15,SEC)]
    both=c[0]&c[1]
    grid(b,90,y+20,39,[(f't{k+1}',{s_:(G if k<2 and s_ in both else INK) for s_ in c[k]}) for k in range(3)],labels=i==2)
b+=[rc(1080,30,18,18,G,r=3),tx(1106,44,'t1 and t2 hit together',14,SEC)]
save('5-interplay',W,H,b)

# 6. density
W,H=1400,400; b=title('Density down and up again gives a new pattern','Output of the prototype, two bars of one gate channel. The hits that stay never move.')
g=setup(DS,0,FREE,(8,8,6)); c=g.channels[0]; one=set(c.hits)
for k in range(7,2,-1): g.set_density(0,k)
two=set(c.hits)
for k in range(4,9): g.set_density(0,k)
three=set(c.hits)
grid(b,190,110,36,[('8 hits',{x:INK for x in one}),('down to 3',{x:INK for x in two}),('back to 8',{x:(INK if x in one else G) for x in three})],h=50,gap=20)
b+=[rc(190,366,18,18,INK,r=3),tx(216,380,'was already in the pattern',14,SEC),rc(430,366,18,18,G,r=3),tx(456,380,'new',14,SEC)]
save('6-density',W,H,b)

# 7. groove
W,H=1400,584; b=title('Groove: from straight to syncopated, a hit at a time','Output of the prototype, two bars of one gate channel at a fixed density. Only the groove changes.')
g=setup(GS,0,FREE,(8,8,6)); c=g.channels[0]; rows=[]; prev=set(c.hits); rows.append(('straight',{x:INK for x in prev}))
for bar in range(1,11):
    g.groove=min(1,bar/8); g.bar()
    if bar%2==0:
        rows.append((f'{bar} bars later',{x:(INK if x in prev else G) for x in c.hits})); prev=set(c.hits)
grid(b,190,105,36,rows,h=46,gap=18)
b+=[rc(190,548,18,18,INK,r=3),tx(216,562,'same as the row above',14,SEC),rc(400,548,18,18,G,r=3),tx(426,562,'moved',14,SEC)]
save('7-groove',W,H,b)
