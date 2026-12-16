import re, uuid, math, sys
LIB='/usr/share/kicad/symbols/'
OUT=sys.argv[1]
ROOT=str(uuid.uuid4())
def U(): return str(uuid.uuid4())
def get(f,n):
    t=open(LIB+f).read(); i=t.find('(symbol "%s"'%n); d=0
    for j in range(i,len(t)):
        if t[j]=='(':d+=1
        elif t[j]==')':
            d-=1
            if d==0:return t[i:j+1]
def F(v): return ('%.3f'%v).rstrip('0').rstrip('.')
FONT='(effects (font (size 1.27 1.27)))'

# ---------- custom symbols ----------
def pin(typ,x,y,ang,length,name,num):
    return f'(pin {typ} line (at {F(x)} {F(y)} {ang}) (length {F(length)}) (name "{name}" (effects (font (size 1.27 1.27)))) (number "{num}" (effects (font (size 1.27 1.27)))))'
pm_pins=[]
left=['D0/RX','D1/TX','D4','D5','D6','D7','D8','D9','D10','D14','D15','D16','RST']
leftnum=['2','1','7','8','9','10','11','12','13','15','16','14','22']
for i,(n,k) in enumerate(zip(left,leftnum)):
    pm_pins.append(pin('bidirectional',-15.24,15.24-2.54*i,0,5.08,n,k))
right=[('D2/SDA','5',15.24),('D3/SCL','6',12.7),('A3','20',7.62),('A2','19',5.08),('A1','18',2.54),('A0','17',0)]
for n,k,y in right: pm_pins.append(pin('bidirectional',15.24,y,180,5.08,n,k))
pm_pins.append(pin('power_out',2.54,27.94,270,5.08,'VCC','21'))
pm_pins.append(pin('power_in',-2.54,27.94,270,5.08,'RAW','24'))
pm_pins.append(pin('power_in',-2.54,-27.94,90,5.08,'GND','3'))
pm_pins.append(pin('power_in',2.54,-27.94,90,5.08,'GND','4'))
PROMICRO=f'''(symbol "manche:ProMicro" (pin_names (offset 1.016)) (in_bom yes) (on_board yes)
 (property "Reference" "U" (at 0 0 0) {FONT}) (property "Value" "ProMicro" (at 0 0 0) {FONT})
 (property "Footprint" "" (at 0 0 0) (effects (font (size 1.27 1.27)) hide)) (property "Datasheet" "" (at 0 0 0) (effects (font (size 1.27 1.27)) hide))
 (symbol "ProMicro_0_1" (rectangle (start -10.16 22.86) (end 10.16 -22.86) (stroke (width 0.254) (type default)) (fill (type background))))
 (symbol "ProMicro_1_1" {' '.join(pm_pins)}))'''
HALL=f'''(symbol "manche:SS49E" (pin_names (offset 0.508)) (in_bom yes) (on_board yes)
 (property "Reference" "U" (at 0 0 0) {FONT}) (property "Value" "SS49E" (at 0 0 0) {FONT})
 (property "Footprint" "" (at 0 0 0) (effects (font (size 1.27 1.27)) hide)) (property "Datasheet" "" (at 0 0 0) (effects (font (size 1.27 1.27)) hide))
 (symbol "SS49E_0_1" (rectangle (start -7.62 7.62) (end 7.62 -7.62) (stroke (width 0.254) (type default)) (fill (type background)))
   (text "HALL" (at 3.81 0 0) (effects (font (size 1.016 1.016)))))
 (symbol "SS49E_1_1" {pin('power_in',0,10.16,270,2.54,'VCC','1')} {pin('power_in',0,-10.16,90,2.54,'GND','2')} {pin('output',-10.16,0,0,2.54,'OUT','3')}))'''

libs={'Interface_Expansion:MCP23017_SP':('Interface_Expansion.kicad_sym','MCP23017_SP'),
      'Switch:SW_Push':('Switch.kicad_sym','SW_Push'),'Device:D':('Device.kicad_sym','D'),
      'Device:C':('Device.kicad_sym','C'),'Connector_Generic:Conn_01x04':('Connector_Generic.kicad_sym','Conn_01x04'),
      'power:GND':('power.kicad_sym','GND'),'power:+5V':('power.kicad_sym','+5V')}
libtext={}
for k,(f,n) in libs.items():
    s=get(f,n); libtext[k]=s.replace(f'(symbol "{n}"',f'(symbol "{k}"',1)
libtext['manche:ProMicro']=PROMICRO; libtext['manche:SS49E']=HALL
def pins_of(k):
    s=libtext[k]; return {m.group(3):(float(m.group(1)),float(m.group(2))) for m in re.finditer(r'\(pin \w+ \w+ \(at ([-\d.]+) ([-\d.]+) \d+\).*?\(number "([^"]*)"',s,re.S)}
PINS={k:pins_of(k) for k in libtext}

items=[]
SEGS=[]; PINPTS=set()
def wire(*pts):
    for a,b in zip(pts,pts[1:]): SEGS.append((tuple(map(lambda v:round(v,3),a)),tuple(map(lambda v:round(v,3),b))))
def emit_wires():
    pts=set(p for s in SEGS for p in s)|PINPTS
    for a,b in SEGS:
        inner=[p for p in pts if p not in (a,b) and min(a[0],b[0])<=p[0]<=max(a[0],b[0]) and min(a[1],b[1])<=p[1]<=max(a[1],b[1]) and abs((b[0]-a[0])*(p[1]-a[1])-(b[1]-a[1])*(p[0]-a[0]))<1e-6]
        chain=[a]+sorted(inner,key=lambda p:(p[0]-a[0])**2+(p[1]-a[1])**2)+[b]
        for u,v in zip(chain,chain[1:]):
            items.append(f'(wire (pts (xy {F(u[0])} {F(u[1])}) (xy {F(v[0])} {F(v[1])})) (stroke (width 0) (type default)) (uuid {U()}))')
def junc(x,y): items.append(f'(junction (at {F(x)} {F(y)}) (diameter 0) (color 0 0 0 0) (uuid {U()}))')
def nc(x,y): items.append(f'(no_connect (at {F(x)} {F(y)}) (uuid {U()}))')
def label(t,x,y,ang=0):
    j='left bottom' if ang in (0,90) else 'right bottom'
    items.append(f'(label "{t}" (at {F(x)} {F(y)} {ang}) (fields_autoplaced) (effects (font (size 1.27 1.27)) (justify {j})) (uuid {U()}))')
def glabel(t,x,y,ang=0,shape='bidirectional'):
    j='left' if ang in (0,90) else 'right'
    items.append(f'(global_label "{t}" (shape {shape}) (at {F(x)} {F(y)} {ang}) (fields_autoplaced) (effects (font (size 1.27 1.27)) (justify {j})) (uuid {U()}) (property "Intersheetrefs" "${{INTERSHEET_REFS}}" (at {F(x)} {F(y)} 0) (effects (font (size 1.27 1.27)) hide)))')
def text(t,x,y,size=1.27,bold=False,just='left bottom',ang=0,color=None):
    b=' bold' if bold else ''
    c=f' (color {color})' if color else ''
    t=t.replace('"','\\"').replace('\n','\\n')
    items.append(f'(text "{t}" (at {F(x)} {F(y)} {ang}) (effects (font (size {size} {size}){b}{c}) (justify {just})) (uuid {U()}))')
def poly(pts,width=0.254,typ='dash',color='0 0 0 0'):
    p=' '.join(f'(xy {F(a)} {F(b)})' for a,b in pts)
    items.append(f'(polyline (pts {p}) (stroke (width {width}) (type {typ}) (color {color})) (fill (type none)) (uuid {U()}))')
def box(x1,y1,x2,y2,**k): poly([(x1,y1),(x2,y1),(x2,y2),(x1,y2),(x1,y1)],**k)

pwr_n=[0]
def pinpos(lib,x,y,ang,num,mirror=False):
    px,py=PINS[lib][num]
    if mirror: px=-px
    a=math.radians(ang); rx=px*math.cos(a)-py*math.sin(a); ry=px*math.sin(a)+py*math.cos(a)
    return (round(x+rx,3), round(y-ry,3))
def sym(lib,ref,val,x,y,ang=0,props=None,mirror=False,hide_val=False,hide_ref=False):
    """props: dict name->(dx,dy,just)"""
    props=props or {}
    def prop(name,v,default,hide):
        dx,dy,j=props.get(name,default)
        h=' hide' if hide else ''
        js=f' (justify {j})' if j else ''
        return f'(property "{name}" "{v}" (at {F(x+dx)} {F(y+dy)} 0) (effects (font (size 1.27 1.27)){js}{h}))'
    pinlist=' '.join(f'(pin "{n}" (uuid {U()}))' for n in PINS[lib])
    m=' (mirror y)' if mirror else ''
    items.append(f'''(symbol (lib_id "{lib}") (at {F(x)} {F(y)} {ang}){m} (unit 1) (in_bom yes) (on_board yes) (dnp no) (uuid {U()})
  {prop("Reference",ref,(0,-5.08,None),hide_ref)} {prop("Value",val,(0,5.08,None),hide_val)}
  (property "Footprint" "" (at {F(x)} {F(y)} 0) (effects (font (size 1.27 1.27)) hide)) (property "Datasheet" "" (at {F(x)} {F(y)} 0) (effects (font (size 1.27 1.27)) hide))
  {pinlist}
  (instances (project "manche_f16" (path "/{ROOT}" (reference "{ref}") (unit 1)))))''')
    r={n:pinpos(lib,x,y,ang,n,mirror) for n in PINS[lib]}
    PINPTS.update(r.values())
    return r
def p5v(x,y):
    pwr_n[0]+=1; sym('power:+5V',f'#PWR{pwr_n[0]:02d}','+5V',x,y,props={'Value':(0,-3.81,None)},hide_ref=True)
def gnd(x,y):
    pwr_n[0]+=1; sym('power:GND',f'#PWR{pwr_n[0]:02d}','GND',x,y,props={'Value':(0,3.81,None)},hide_ref=True)

# ---------- header ----------
text('F-16 SIDE STICK  -  USB JOYSTICK FOR DCS WORLD',12.7,27.94,size=3.5,bold=True)
text('Pro Micro (ATmega32U4) as USB HID  |  2 Hall-effect axes  |  26 buttons via I2C MCP23017 diode matrix',12.7,33.02,size=1.8)

# ---------- BASE ----------
BLUE='0 90 160 1'
box(10.16,40.64,143.51,193.04,width=0.3,color=BLUE)
text('BASE / GIMBAL',12.7,45.72,size=2.2,bold=True,color=BLUE)
X,Y=63.5,101.6
u1=sym('manche:ProMicro','U1','Pro Micro (ATmega32U4)',X,Y,props={'Reference':(-5.08,-27.94,'right'),'Value':(-5.08,-25.4,'right')})
for n in ['2','1','7','8','9','10','11','12','13','15','16','14','22','24','19','20']: nc(*u1[n])
p5v(*u1['21'])
wire(u1['3'],u1['4']); gnd(*u1['4'])
text('USB-C to PC\n(HID joystick)',20.32,101.6,size=1.5,just='left')
# SDA / SCL to J1
j1x,j1y=134.62,60.96
j1=sym('Connector_Generic:Conn_01x04','J1','Base end',j1x,j1y,props={'Reference':(0,-5.08,None),'Value':(0,10.16,None)})
wire(u1['5'],(83.82,86.36),(83.82,j1[ '2'][1]),j1['2'])
wire(u1['6'],(86.36,88.9),(86.36,j1['3'][1]),j1['3'])
label('SDA',99.06,j1['2'][1]); label('SCL',99.06,j1['3'][1])
wire(j1['1'],(124.46,j1['1'][1])); p5v(124.46,j1['1'][1])
wire(j1['4'],(124.46,j1['4'][1])); gnd(124.46,j1['4'][1])
# Hall sensors
hp=sym('manche:SS49E','U2','SS49E',116.84,99.06,props={'Reference':(8.89,-6.35,'left'),'Value':(8.89,-3.81,'left')})
wire(u1['18'],hp['3']); p5v(*hp['1']); gnd(*hp['2'])
text('PITCH axis (Y)\nfwd / back',125.73,101.6,size=1.27,just='left top')
hr=sym('manche:SS49E','U3','SS49E',116.84,134.62,props={'Reference':(8.89,-6.35,'left'),'Value':(8.89,-3.81,'left')})
wire(u1['17'],(88.9,101.6),(88.9,134.62),hr['3']); p5v(*hr['1']); gnd(*hr['2'])
text('ROLL axis (X)\nleft / right',125.73,137.16,size=1.27,just='left top')
label('A1_PITCH',91.44,99.06); label('A0_ROLL',91.44,134.62)
text('Linear Hall sensors read magnets on\nthe gimbal: 0-5 V analog, 16x oversampled.',91.44,160.02,size=1.27,just='left top')

# ---------- CABLE ----------
cols=[('255 140 0 1','VCC  orange'),('0 150 60 1','SDA  green'),('0 90 220 1','SCL  blue'),('130 80 40 1','GND  brown')]
for i,(c,n) in enumerate(cols):
    y=j1y-2.54+2.54*i
    poly([(137.16,y),(162.56,y)],width=0.6,typ='solid',color=c)
text('4-wire cable\nthrough stick tube',149.86,53.34,size=1.27,just='bottom')
text('orange VCC / green SDA\nblue SCL / brown GND',149.86,76.2,size=1.0,just='top')

# ---------- GRIP ----------
RED='170 30 30 1'
box(146.05,40.64,406.4,205.74,width=0.3,color=RED)
text('GRIP',148.59,45.72,size=2.2,bold=True,color=RED)
j2=sym('Connector_Generic:Conn_01x04','J2','Grip end',165.1,j1y,mirror=True,props={'Reference':(0,-5.08,None),'Value':(0,10.16,None)})
wire(j2['1'],(175.26,j2['1'][1])); p5v(175.26,j2['1'][1])
wire(j2['4'],(175.26,j2['4'][1])); gnd(175.26,j2['4'][1])
MX,MY=215.9,116.84
u4=sym('Interface_Expansion:MCP23017_SP','U4','MCP23017',MX,MY,props={'Reference':(3.81,-29.21,'left'),'Value':(3.81,-26.67,'left')})
wire(j2['2'],(182.88,j2['2'][1]),(182.88,u4['13'][1]),u4['13'])
wire(j2['3'],(180.34,j2['3'][1]),(180.34,u4['12'][1]),u4['12'])
label('SDA',185.42,u4['13'][1]); label('SCL',185.42,u4['12'][1])
p5v(*u4['9']); gnd(*u4['10'])
nc(*u4['19']); nc(*u4['20'])
r=u4['18']; wire(r,(190.5,r[1])); p5v(190.5,r[1])
a2,a1,a0=u4['17'],u4['16'],u4['15']
for p in (a2,a1,a0): wire(p,(193.04,p[1]))
wire((193.04,a2[1]),(193.04,a0[1]+2.54)); junc(193.04,a1[1]); junc(193.04,a0[1]); gnd(193.04,a0[1]+2.54)
text('I2C address 0x20\n(A0-A2 to GND)',166.37,140.97,size=1.27,just='left top')
text('CJMCU MCP23017 breakout\nmounted inside the grip',203.2,152.4,size=1.27,just='left top')
c1=sym('Device:C','C1','100nF',193.04,78.74,props={'Reference':(2.54,-1.27,'left'),'Value':(2.54,1.27,'left')})
p5v(*c1['1']); gnd(*c1['2'])
GPB={0:'6',}  # placeholder
gpb_pins=['1','2','3','4','5','6','7','8']; gpa_pins=['21','22','23','24','25','26','27','28']
for i in range(5):
    p=u4[gpb_pins[i]]; wire(p,(238.76,p[1])); glabel(f'GPB{i}',238.76,p[1])
for i in range(5,8): nc(*u4[gpb_pins[i]])
for i in range(6):
    p=u4[gpa_pins[i]]; wire(p,(238.76,p[1])); glabel(f'GPA{i}',238.76,p[1])
for i in range(6,8): nc(*u4[gpa_pins[i]])

# ---------- MATRIX ----------
text('BUTTON MATRIX  6 rows (GPA) x 5 columns (GPB)',256.54,50.8,size=1.8,bold=True)
text('One GPA row is pulled LOW at a time; GPB columns use internal pull-ups.\nA pressed switch pulls its column LOW. 1N4148 diodes (cathode to GPA) stop ghosting.',256.54,53.34,size=1.1,just='left top')
rows=['DMS','TMS','CMS','MISC','MSL','TRIM']   # GPA0..5 as wired
colfun=['PUSH','DOWN','LEFT','RIGHT','UP']       # GPB0..4 as wired
hat={'DMS':'DMS','TMS':'TMS','CMS':'CMS','TRIM':'TRIM'}
order=[('TMS',c) for c in ['UP','DOWN','LEFT','RIGHT','PUSH']]+[('DMS',c) for c in ['UP','DOWN','LEFT','RIGHT','PUSH']]+\
      [('CMS',c) for c in ['UP','DOWN','LEFT','RIGHT','PUSH']]+[('TRIM',c) for c in ['UP','DOWN','LEFT','RIGHT','PUSH']]+\
      [('MISC','UP'),('MISC','DOWN'),('MISC','LEFT'),('MISC','RIGHT'),('MISC','PUSH'),('MSL','UP')]
misc={'UP':'WEAPON RELEASE','DOWN':'TRIGGER STAGE 1','LEFT':'TRIGGER STAGE 2','RIGHT':'PADDLE','PUSH':'PINKY'}
def name(g,c):
    if g=='MISC': return misc[c]
    if g=='MSL': return 'MISSILE STEP'
    return f'{g} {c}'
X0,PX=276.86,22.86; Y0,PY=81.28,22.86; XL=264.16; YT=68.58
colx=[X0+PX*c for c in range(5)]; rowy=[Y0+PY*r for r in range(6)]
used={}
for n,(g,c) in enumerate(order,1):
    used[(rows.index(g),colfun.index(c))]=(n,name(g,c))
lastrow={c:max(r for (r,cc) in used if cc==c) for c in range(5)}
for c in range(5):
    x=colx[c]; wire((x,YT),(x,rowy[lastrow[c]]-7.62)); glabel(f'GPB{c}',x,YT,ang=90)
for r in range(6):
    y=rowy[r]; lastc=max(cc for (rr,cc) in used if rr==r)
    wire((XL,y),(colx[lastc]+15.24,y)); glabel(f'GPA{r}',XL,y,ang=180)
for (r,c),(n,nm) in sorted(used.items()):
    x,y=colx[c],rowy[r]; sy=y-7.62
    sw=sym('Switch:SW_Push',f'SW{n}',nm,x+7.62,sy,props={'Reference':(0,2.54,None),'Value':(0,-4.6,None)})
    d=sym('Device:D',f'D{n}','1N4148',x+15.24,y-3.81,ang=90,props={'Reference':(1.905,0,'left'),'Value':(0,0,None)},hide_val=True)
    wire((x,sy),sw['1']); wire(sw['2'],d['2'])
    if r!=lastrow[c]: junc(x,sy)
    lastc=max(cc for (rr,cc) in used if rr==r)
    if c!=lastc: junc(*d['1'])
text('SWn = joystick button n in Windows / DCS.  All diodes 1N4148.',256.54,203.2,size=1.1)

# ---------- NOTES ----------
notes='''NOTES
1. The Pro Micro runs the Arduino Joystick Library and shows up in Windows as a USB game controller (2 axes + 26 buttons).
2. Only 4 wires run from the base up the stick tube to the grip: +5V, GND, SDA, SCL (I2C at 100 kHz).
3. 6 x 5 matrix: 4 four-way hats with push (TMS, DMS, CMS, TRIM) = 20 switches, plus weapon release, 2-stage trigger,
    paddle, pinky and missile step = 26 switches on 11 MCP23017 pins.
4. Axis calibration (center + 4 end stops) is stored in EEPROM; firmware unmixes X/Y cross-talk from the gimbal geometry.'''
text(notes,12.7,215.9,size=2.0,just='left top')

emit_wires()
lib='\n'.join(libtext.values())
doc=f'''(kicad_sch (version 20230121) (generator eeschema)
 (uuid {ROOT})
 (paper "A3")
 (title_block (title "F-16 Side Stick for DCS World") (date "2026-12-12") (rev "1.2") (company "")
   (comment 1 "Pro Micro + MCP23017 I2C diode matrix + SS49E Hall axes") (comment 2 "Firmware: manche_f16.ino v1.2"))
 (lib_symbols
{lib}
 )
{chr(10).join(items)}
 (sheet_instances (path "/" (page "1")))
)
'''
open(OUT,'w').write(doc)
print('ok',len(items))
