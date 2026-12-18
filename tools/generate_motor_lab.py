#!/usr/bin/env python3
# Copyright 2026 Song Youngwoon
# SPDX-License-Identifier: Apache-2.0
"""Original modular sports car and proving ground; deterministic, Python stdlib only.
Run python tools/generate_motor_lab.py. Meshes, HDR and scene are authored here.
"""
from __future__ import annotations
from collections import defaultdict
from pathlib import Path
import hashlib
import json
import math
import random
import struct

ROOT = Path(__file__).resolve().parents[1] / 'native' / 'worlds' / 'motor-lab'
TAU = math.tau

def add(a,b): return tuple(x+y for x,y in zip(a,b))
def sub(a,b): return tuple(x-y for x,y in zip(a,b))
def mul(a,s): return tuple(x*s for x in a)
def cross(a,b): return (a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0])
def dot(a,b): return sum(x*y for x,y in zip(a,b))
def unit(a):
 n=math.sqrt(dot(a,a));return mul(a,1/n) if n>1e-12 else (0.,1.,0.)
def linear(hex):
 values=[int(hex[i:i+2],16)/255 for i in (1,3,5)]
 return [v/12.92 if v<=.04045 else ((v+.055)/1.055)**2.4 for v in values]
def rotate(p,angles):
 x,y,z=p
 for axis,angle in enumerate(angles):
  c,s=math.cos(math.radians(angle)),math.sin(math.radians(angle))
  if axis==0:y,z=y*c-z*s,y*s+z*c
  elif axis==1:x,z=x*c+z*s,-x*s+z*c
  else:x,y=x*c-y*s,x*s+y*c
 return x,y,z

class Model:
 def __init__(self,name):
  self.name=name;self.groups=defaultdict(lambda:[[],[],[]]);self.materials=[];self.by_name={}
 def material(self,name,color,metal=0,rough=.65,emission=None,unlit=False):
  value={'name':name,'pbrMetallicRoughness':{'baseColorFactor':[*linear(color),1],'metallicFactor':metal,'roughnessFactor':rough}}
  if emission:value['emissiveFactor']=linear(emission)
  if unlit:value['extensions']={'KHR_materials_unlit':{}}
  self.by_name[name]=len(self.materials);self.materials.append(value)
 def geometry(self,material,positions,normals,indices,colors=None):
  group=self.groups[material];start=len(group[0])
  group[0].extend(positions);group[1].extend(unit(n) for n in normals);group[2].extend(i+start for i in indices)
 def quad(self,material,points):
  normal=unit(cross(sub(points[1],points[0]),sub(points[2],points[0])))
  self.geometry(material,points,[normal]*4,[0,1,2,0,2,3])
 def box(self,mat,center,size,angles=(0,0,0)):
  x,y,z=mul(size,.5)
  faces=[[(x,-y,-z),(x,y,-z),(x,y,z),(x,-y,z)],[(-x,-y,z),(-x,y,z),(-x,y,-z),(-x,-y,-z)],[(-x,y,-z),(-x,y,z),(x,y,z),(x,y,-z)],[(-x,-y,z),(-x,-y,-z),(x,-y,-z),(x,-y,z)],[(-x,-y,z),(x,-y,z),(x,y,z),(-x,y,z)],[(x,-y,-z),(-x,-y,-z),(-x,y,-z),(x,y,-z)]]
  for face in faces:self.quad(mat,[add(center,rotate(v,angles)) for v in face])
 def beam(self,mat,a,b,width,depth=None):
  axis=unit(sub(b,a));right=unit(cross(axis,(0,0,1) if abs(axis[2])<.9 else (0,1,0)));up=unit(cross(right,axis))
  points=[]
  for center in (a,b):
   for x,y in ((-1,-1),(1,-1),(1,1),(-1,1)):
    points.append(add(center,add(mul(right,x*width/2),mul(up,y*(depth or width)/2))))
  for face in [(0,3,2,1),(4,5,6,7),(0,1,5,4),(1,2,6,5),(2,3,7,6),(3,0,4,7)]:self.quad(mat,[points[i] for i in face])
 def torus(self,mat,center,radius,tube,segments=96,sides=8,angles=(0,0,0),begin=0,end=TAU):
  p=[];n=[];indices=[]
  for i in range(segments+1):
   u=begin+(end-begin)*i/segments
   for j in range(sides+1):
    v=TAU*j/sides;normal=(math.cos(u)*math.cos(v),math.sin(u)*math.cos(v),math.sin(v))
    vertex=((radius+tube*math.cos(v))*math.cos(u),(radius+tube*math.cos(v))*math.sin(u),tube*math.sin(v))
    p.append(add(center,rotate(vertex,angles)));n.append(rotate(normal,angles))
  for i in range(segments):
   for j in range(sides):
    a=i*(sides+1)+j;b=a+sides+1;indices.extend([a,b,a+1,a+1,b,b+1])
  self.geometry(mat,p,n,indices)
 def sphere(self,mat,center,radius,segments=48,rings=24):
  p=[];n=[];indices=[]
  for i in range(rings+1):
   theta=math.pi*i/rings
   for j in range(segments+1):
    phi=TAU*j/segments;normal=(math.sin(theta)*math.cos(phi),math.cos(theta),math.sin(theta)*math.sin(phi))
    p.append(add(center,mul(normal,radius)));n.append(normal)
  for i in range(rings):
   for j in range(segments):
    a=i*(segments+1)+j;b=a+segments+1
    if i:indices.extend([a,a+1,b])
    if i<rings-1:indices.extend([a+1,b+1,b])
  self.geometry(mat,p,n,indices)
 def ring(self,mat,center,inner,outer,segments=96,angles=(0,0,0),begin=0,end=TAU):
  # An opaque annulus; use many geometric light strips instead of alpha fog.
  p=[];n=[];indices=[]
  for i in range(segments+1):
   angle=begin+(end-begin)*i/segments
   for radius in (inner,outer):
    p.append(add(center,rotate((radius*math.cos(angle),0,radius*math.sin(angle)),angles)));n.append(rotate((0,1,0),angles))
  for i in range(segments):
   a=i*2;indices.extend([a,a+2,a+1,a+1,a+2,a+3])
  self.geometry(mat,p,n,indices)
 def save(self,path):
  data=bytearray();views=[];accessors=[];primitives=[];vertices=triangles=0
  def accessor(rows,kind,component=5126,target=34962,bounds=False):
   size={'SCALAR':1,'VEC3':3}[kind];flat=rows if size==1 else [v for row in rows for v in row]
   while len(data)%4:data.append(0)
   encoded=struct.pack('<'+({5126:'f',5123:'H',5125:'I'}[component]*len(flat)),*flat)
   views.append({'buffer':0,'byteOffset':len(data),'byteLength':len(encoded),'target':target});data.extend(encoded)
   value={'bufferView':len(views)-1,'componentType':component,'count':len(rows),'type':kind}
   if bounds:value.update(min=[min(row[i] for row in rows) for i in range(size)],max=[max(row[i] for row in rows) for i in range(size)])
   accessors.append(value);return len(accessors)-1
  for name,(p,n,ii) in self.groups.items():
   if not ii:continue
   assert all(math.isfinite(v) for row in p+n for v in row)
   assert all(abs(math.sqrt(dot(normal,normal))-1)<1e-5 for normal in n)
   attributes={'POSITION':accessor(p,'VEC3',bounds=True),'NORMAL':accessor(n,'VEC3')}
   primitives.append({'attributes':attributes,'indices':accessor(ii,'SCALAR',5123 if len(p)<=65535 else 5125,34963),'material':self.by_name[name],'mode':4})
   vertices+=len(p);triangles+=len(ii)//3
  assert vertices<=65536 and triangles<=65536,(self.name,vertices,triangles)
  document={'asset':{'version':'2.0','generator':'LINK MOTOR LAB original art 1.0','copyright':'Copyright 2026 Song Youngwoon. Apache-2.0.'},'scene':0,'scenes':[{'nodes':[0]}],'nodes':[{'name':self.name,'mesh':0}],'meshes':[{'name':self.name,'primitives':primitives}],'materials':self.materials,'buffers':[{'byteLength':len(data)}],'bufferViews':views,'accessors':accessors}
  if any('extensions' in value for value in self.materials):document['extensionsUsed']=['KHR_materials_unlit']
  body=json.dumps(document,separators=(',',':'),ensure_ascii=False).encode()
  body+=b' '*((-len(body))%4);data+=b'\0'*((-len(data))%4)
  blob=struct.pack('<III',0x46546c67,2,12+8+len(body)+8+len(data))+struct.pack('<II',len(body),0x4e4f534a)+body+struct.pack('<II',len(data),0x004e4942)+data
  assert len(blob)<16*1024*1024
  path.parent.mkdir(parents=True,exist_ok=True);path.write_bytes(blob)
  return {'file':path.name,'bytes':len(blob),'vertices':vertices,'triangles':triangles,'sha256':hashlib.sha256(blob).hexdigest()}



def palette(m):
 for name,color,metal,rough in [('white','#DDE6E8',.38,.25),('paint','#147A9B',.65,.23),('dark','#111E26',.25,.42),('carbon','#16272F',.60,.48),('rubber','#111619',0,.88),('silver','#A8BAC0',.86,.28),('steel','#5F7780',.88,.38),('red','#D84631',.35,.35),('glass','#15343F',.7,.15),('orange','#F58B30',.15,.45),('concrete','#BEC9C7',0,.90),('asphalt','#293B42',0,.95),('tarmac','#405258',0,.94),('grass','#7B9265',0,1),('chalk','#ECEBD8',0,.72),('teal','#21969C',.10,.43),('mountain','#6B7E79',0,.97),('hill','#8A9B83',0,.97)]:m.material(name,color,metal,rough)
 m.material('light','#E5F6E8',0,.4,'#D1F9EC');m.material('tail','#B72022',0,.5,'#E93D31')
 glass=m.materials[m.by_name['glass']];glass['pbrMetallicRoughness']['baseColorFactor'][3]=.24;glass['pbrMetallicRoughness']['metallicFactor']=.1;glass['alphaMode']='BLEND';glass['doubleSided']=True
def model(name):
 m=Model(name);palette(m);return m

def cylinder(m,mat,center,radius,length,segments=32,axis='x'):
 points=[]
 for end in (-1,1):
  for i in range(segments):
   a=TAU*i/segments;p=(end*length/2,radius*math.sin(a),radius*math.cos(a))
   if axis=='y':p=(-p[1],p[0],p[2])
   if axis=='z':p=(-p[2],p[1],p[0])
   points.append(add(center,p))
 for i in range(segments):
  j=(i+1)%segments;m.quad(mat,[points[i],points[i+segments],points[j+segments],points[j]])
 for end in (0,1):
  cap=points[end*segments:(end+1)*segments]
  for i in range(1,segments-1):
   tri=[cap[0],cap[i],cap[i+1]]
   if end==1:tri.reverse()
   n=unit(cross(sub(tri[1],tri[0]),sub(tri[2],tri[0])));m.geometry(mat,tri,[n]*3,[0,1,2])

def loft(m,mat,sections):
 rings=[]
 for z,w,bottom,shoulder,top in sections:rings.append([(-w*.82,bottom,z),(w*.82,bottom,z),(w,shoulder,z),(w*.82,top,z),(-w*.82,top,z),(-w,shoulder,z)])
 for a,b in zip(rings,rings[1:]):
  for i in range(6):
   j=(i+1)%6;m.quad(mat,[a[i],a[j],b[j],b[i]])
 for ring,reverse in ((rings[0],True),(rings[-1],False)):
  for i in range(1,5):
   tri=[ring[0],ring[i],ring[i+1]]
   if reverse:tri.reverse()
   n=unit(cross(sub(tri[1],tri[0]),sub(tri[2],tri[0])));m.geometry(mat,tri,[n]*3,[0,1,2])

def unit_box():
 m=Model('Reusable neutral PBR box');m.material('unit','#FFFFFF',0,.6);m.box('unit',(0,0,0),(1,1,1));return m

def wheels():
 m=model('Forged six-spoke wheel and treaded tire');m.torus('rubber',(0,0,0),.267,.073,64,12,angles=(0,90,0))
 for side in (-1,1):
  cylinder(m,'rubber',(side*.085,0,0),.323,.028,48);cylinder(m,'silver',(side*.113,0,0),.244,.019,48);cylinder(m,'dark',(side*.124,0,0),.215,.021,48)
  for i in range(6):
   a=TAU*i/6;m.beam('silver',(side*.138,.055*math.sin(a),.055*math.cos(a)),(side*.138,.205*math.sin(a+.14),.205*math.cos(a+.14)),.038,.025)
  cylinder(m,'silver',(side*.15,0,0),.055,.026,24)
  for i in range(5):
   a=TAU*i/5;cylinder(m,'dark',(side*.168,.036*math.sin(a),.036*math.cos(a)),.006,.008,8)
 for i in range(40):
  a=TAU*i/40;m.box('dark',(0,.337*math.sin(a),.337*math.cos(a)),(.15,.006,.012),angles=(-math.degrees(a),0,0))
 return m

def chassis():
 m=model('Aluminum spaceframe and undertray');m.box('carbon',(0,.03,0),(1.64,.11,3.92))
 for x in (-.69,.69):m.box('steel',(x,.13,0),(.10,.16,3.72))
 for z in (-1.47,-.70,.76,1.49):m.box('silver',(0,.13,z),(1.55,.09,.09))
 for side in (-1,1):m.beam('steel',(side*.69,.15,-.7),(side*.69,.66,.5),.065)
 return m

def hood():
 m=model('Cobalt sculpted front clamshell');loft(m,'paint',[(-.89,.82,-.13,-.02,.04),(-.57,.95,-.15,.05,.13),(.49,.88,-.12,.06,.20),(.70,.75,-.11,.03,.19)])
 for x in (-.49,.49):
  m.box('dark',(x,.16,.14),(.16,.014,.43),angles=(5,0,0))
  for z in (-.02,.09,.20,.31):m.box('steel',(x,.173,z),(.155,.010,.012),angles=(5,0,0))
 m.box('white',(0,.205,.52),(.12,.012,.24),angles=(4,0,0));return m

def rear_deck():
 m=model('Pearl rear quarter deck');loft(m,'white',[(-.72,.79,-.12,.05,.16),(.27,.96,-.15,.02,.10),(.72,.84,-.16,-.05,.02)])
 m.box('paint',(0,.175,-.45),(1.54,.02,.16),angles=(-7,0,0))
 for x in (-.6,.6):m.box('dark',(x,.15,.02),(.18,.015,.37))
 m.box('carbon',(0,.22,.50),(1.87,.075,.24))
 for x in (-.67,.67):m.box('steel',(x,.12,.50),(.035,.18,.05))
 return m

def cabin():
 m=model('Safety cell with panoramic glazing')
 windshield=[(-.75,.02,-.73),(.75,.02,-.73),(.60,.52,-.27),(-.60,.52,-.27)];m.quad('glass',windshield)
 rear=[(-.61,.51,.50),(.61,.51,.50),(.77,.03,.86),(-.77,.03,.86)];m.quad('glass',rear);m.box('carbon',(0,.54,.12),(1.23,.065,.84))
 for side in (-1,1):
  m.beam('white',(side*.75,0,-.73),(side*.60,.52,-.27),.050,.045);m.beam('white',(side*.60,.52,.50),(side*.77,0,.86),.062,.06);m.beam('dark',(side*.62,.50,-.27),(side*.62,.50,.50),.035,.025);m.beam('steel',(side*.76,.02,-.13),(side*.62,.51,-.08),.035,.035)
 return m

def door():
 m=model('Beveled removable door panel');loft(m,'paint',[(-.78,.045,-.18,-.06,.10),(.67,.045,-.16,-.01,.16)]);m.box('white',(-.012,.145,-.06),(.105,.055,1.43));m.box('dark',(.062,.10,.36),(.024,.035,.16));return m

def bumper():
 m=model('Detachable impact beam and fascia');loft(m,'white',[(-.19,.81,-.13,-.08,.025),(.18,.91,-.13,.05,.13)]);m.box('dark',(0,-.012,-.198),(1.34,.14,.022))
 for x in (-.34,0,.34):m.box('steel',(x,-.013,-.219),(.025,.12,.015))
 m.box('carbon',(0,-.17,-.10),(1.92,.045,.39));return m

def engine():
 m=model('Twin-bank engine and ancillary plumbing');m.box('steel',(0,0,0),(.65,.28,.72))
 for side in (-1,1):
  m.box('silver',(side*.20,.18,0),(.24,.16,.72),angles=(0,0,-side*18));m.box('red',(side*.25,.29,0),(.17,.055,.70))
  for z in (-.23,0,.23):cylinder(m,'steel',(side*.39,.09,z),.055,.19,16);m.beam('dark',(side*.40,.13,z),(side*.50,-.1,z+.11),.036)
 m.box('dark',(0,.25,0),(.13,.15,.63))
 for z in (-.24,-.12,0,.12,.24):m.box('silver',(0,.34,z),(.12,.018,.018))
 cylinder(m,'silver',(0,-.05,.42),.15,.15,32,axis='z');return m

def suspension():
 m=model('Independent double-wishbone corner')
 for yy in (-.13,.10):m.beam('steel',(-.24,yy,-.17),(.22,yy,0),.028);m.beam('steel',(-.24,yy,.17),(.22,yy,0),.028)
 cylinder(m,'red',(-.08,.12,0),.047,.39,16,axis='y');cylinder(m,'steel',(-.08,.12,0),.024,.49,16,axis='y')
 for i in range(64):
  a=TAU*6*i/64;b=TAU*6*(i+1)/64;p=(-.08+.071*math.cos(a),-.03+i*.30/64,.071*math.sin(a));q=(-.08+.071*math.cos(b),-.03+(i+1)*.30/64,.071*math.sin(b));m.beam('silver',p,q,.011)
 return m

def brake():
 m=model('Vented brake rotor and fixed caliper');cylinder(m,'steel',(0,0,0),.185,.026,48);cylinder(m,'silver',(.016,0,0),.08,.036,32)
 for i in range(18):
  a=TAU*i/18;cylinder(m,'dark',(.017,.14*math.sin(a),.14*math.cos(a)),.006,.003,8)
 m.box('red',(.014,.105,.10),(.10,.19,.09),angles=(25,0,0));return m

def interior():
 m=model('Twin bucket seats and cockpit instruments')
 for x in (-.39,.39):
  m.box('dark',(x,.16,.25),(.52,.15,.58));m.box('carbon',(x,.49,.49),(.50,.65,.13),angles=(-9,0,0));m.box('dark',(x,.80,.56),(.33,.16,.14),angles=(-9,0,0))
  for side in (-1,1):m.box('steel',(x+side*.255,.46,.42),(.045,.36,.22),angles=(-9,0,0))
 m.box('carbon',(0,.51,-.49),(1.38,.18,.35));m.torus('dark',(-.36,.62,-.39),.14,.022,48,8,angles=(12,0,0));m.beam('silver',(-.36,.62,-.4),(-.36,.48,-.44),.035);m.box('silver',(0,.30,0),(.16,.24,.62));return m

def ground():
 m=model('MOTOR LAB proving-ground pavements');m.box('grass',(0,-.30,-100),(430,.6,380));m.box('concrete',(0,-.12,-104),(155,.22,308));m.box('asphalt',(0,.001,-38),(14,.014,122));m.box('asphalt',(26,.002,-110),(18,.016,250))
 for x in (-7.15,7.15,16.6,35.4):m.box('chalk',(x,.014,-90),(.10,.008,218))
 for z in range(-225,18,12):m.box('chalk',(26,.016,z),(.12,.008,5.6))
 for z in range(-85,12,10):
  for x in (-4.8,4.8):m.box('orange',(x,.016,z),(.085,.008,4))
 for z in range(-215,-120,5):m.box('chalk',(30.5,.018,z),(7,.009,.07))
 for i in range(7):m.box('teal',(26,.021,-180-i*4),(17.5,.009,.13))
 cx,cz=97,-105;inner,outer=43,61;m.ring('asphalt',(cx,.007,cz),inner,outer,192)
 for r in (inner+.35,outer-.35):m.ring('chalk',(cx,.019,cz),r,r+.12,192)
 for i in range(64):
  a=TAU*i/64;m.ring('chalk',(cx,.020,cz),51.8,51.95,2,begin=a,end=a+.045)
 m.box('tarmac',(62,.003,30),(173,.014,28));m.ring('asphalt',(-43,.006,-125),22,37,128)
 for r in (22.3,36.7):m.ring('chalk',(-43,.019,-125),r,r+.10,128)
 for x in range(-53,-16,6):m.box('chalk',(x,.014,15),(.08,.009,11));m.box('chalk',(x+2.8,.014,9.5),(5.6,.009,.08))
 for z in (8,-20):m.box('teal',(0,.021,z),(13,.009,.18))
 for z in (-94,-96,-98):
  for x in range(-5,6,2):m.box('orange',(x,.022,z),(1,.010,.5))
 return m

def campus():
 m=model('Research hangar and distant highlands')
 for x in (-55,-20):
  for z in (2,31):m.box('steel',(x,3,z),(.30,6,.30))
 m.box('white',(-37.5,6.0,16.5),(37,.26,31));m.box('dark',(-37.5,6.35,16.5),(38,.45,32));m.box('concrete',(-55,2.8,16.5),(.32,5.6,29));m.box('white',(-37.5,2.8,31),(35,5.6,.32));m.box('glass',(-37.5,3.4,30.8),(27,2.5,.06))
 for z in (4,14,24):m.box('light',(-37.5,5.82,z),(24,.025,.06));m.box('steel',(-37.5,5.55,z),(35,.30,.10))
 for x in (-43,-32):m.box('dark',(x,.28,16),(1,.56,7));m.box('silver',(x,.58,16),(.76,.06,7))
 for x in (-50,-45,-40):
  m.box('teal',(x,1,28),(3.8,2,1.5))
  for y in (.4,.8,1.2,1.6):m.box('silver',(x,y,27.23),(3.5,.035,.04))
 for z in (-45,-130,-218):
  for x in (15.5,36.5):m.box('steel',(x,3.5,z),(.18,7,.18));m.box('light',(x,7,z),(.8,.15,.7))
  m.box('dark',(26,6.4,z),(21,.25,.28))
 for x in (-77,170):
  m.box('steel',(x,1,-105),(.10,.06,300));m.box('steel',(x,1.65,-105),(.10,.05,300))
  for z in range(-255,50,10):m.box('steel',(x,.85,z),(.08,1.7,.08))
 rng=random.Random(9027)
 for side in (-1,1):
  for layer in range(3):
   x=side*(240+layer*90)
   for k in range(12):
    z=-370+k*63;peak=rng.uniform(30,85)+layer*20;v=[(x-side*55,-.4,z-42),(x+side*55,-.4,z-42),(x+side*55,-.4,z+42),(x-side*55,-.4,z+42),(x+rng.uniform(-15,15),peak,z+rng.uniform(-16,16))]
    for face in ((0,1,4),(1,2,4),(2,3,4),(3,0,4)):
     tri=[v[i] for i in face];n=unit(cross(sub(tri[1],tri[0]),sub(tri[2],tri[0])));m.geometry('mountain' if layer else 'hill',tri,[n]*3,[0,1,2])
 return m

def cone():
 m=model('High-visibility marker');m.box('rubber',(0,.025,0),(.40,.05,.40))
 for lo,hi,rlo,rhi,mat in [(0,.18,.15,.105,'orange'),(.18,.28,.105,.08,'chalk'),(.28,.48,.08,.022,'orange')]:
  p=[]
  for y,r in ((lo+.05,rlo),(hi+.05,rhi)):p.append([(r*math.cos(TAU*i/24),y,r*math.sin(TAU*i/24)) for i in range(24)])
  for i in range(24):m.quad(mat,[p[0][i],p[1][i],p[1][(i+1)%24],p[0][(i+1)%24]])
 return m

def daylight(path):
 width,height=512,256;blob=bytearray(f'#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y {height} +X {width}\n'.encode());sun=unit((-.45,.70,.55))
 for y in range(height):
  latitude=math.pi*(.5-(y+.5)/height);row=[]
  for x in range(width):
   phi=TAU*((x+.5)/width-.5);direction=(math.cos(latitude)*math.sin(phi),math.sin(latitude),-math.cos(latitude)*math.cos(phi));altitude=direction[1]
   if altitude>=0:
    haze=math.exp(-altitude*6);rgb=[.20+.38*haze,.42+.37*haze,.68+.24*haze];cloud=max(0,math.sin(phi*5+altitude*15)+.5*math.sin(phi*13-altitude*31)-.8)*math.exp(-((altitude-.22)/.17)**2)*.22;sunspot=math.exp(-(1-dot(direction,sun))/.00014)*13;rgb=[v+cloud+sunspot*(1 if i==0 else .9 if i==1 else .75) for i,v in enumerate(rgb)]
   else:rgb=[.20,.24,.20]
   maximum=max(rgb);mantissa,exponent=math.frexp(maximum);scale=mantissa*256/maximum;row.append(tuple(max(0,min(255,int(v*scale))) for v in rgb)+(exponent+128,))
  blob.extend((2,2,width>>8,width&255))
  for channel in range(4):
   channel_data=bytes(p[channel] for p in row)
   for start in range(0,width,128):packet=channel_data[start:start+128];blob.append(len(packet));blob.extend(packet)
 path.parent.mkdir(parents=True,exist_ok=True);path.write_bytes(blob);return {'file':'lighting/'+path.name,'bytes':len(blob),'sha256':hashlib.sha256(blob).hexdigest(),'width':width,'height':height}

def write(path,text):path.parent.mkdir(parents=True,exist_ok=True);path.write_text(text,encoding='utf-8',newline='\n')
def value(v):return json.dumps(v,separators=(',',':'),ensure_ascii=False)
class Scene:
 def __init__(self):self.lines=['scene {'];self.depth=1;self.nodes=0;self.parts=[];self.colliders=[]
 def open(self,kind,identifier,**fields):
  self.lines.append('  '*self.depth+kind+' '+identifier+' {');self.depth+=1;self.nodes+=1
  for key,v in fields.items():self.field(key,v)
 def field(self,key,v):self.lines.append('  '*self.depth+key+': '+value(v)+';')
 def close(self):self.depth-=1;self.lines.append('  '*self.depth+'}')
 def model(self,identifier,file,position=None,**fields):
  self.open('element',identifier,geometry={'type':'model','source':'models/'+file})
  if position is not None:self.field('position',position)
  for key,v in fields.items():self.field(key,v)
  self.close()
 def box(self,identifier,position,size,style,**fields):self.model(identifier,'unit-box.glb',position,scale=size,style=style,**fields)
 def text(self,identifier,text,position,size,style='label',**fields):self.open('element',identifier,geometry={'type':'plane','size':size},position=position,text=text,style=style,raycast=False,**fields);self.close()
 def part(self,identifier,file,position,kind,mass,strength,crumple=.2,detach=True,explode=None,**fields):
  specification={'kind':kind,'mass':mass,'strength':strength,'crumple':crumple,'detach':detach}
  for k in ('axle','side'):
   if k in fields:specification[k]=fields.pop(k)
  if explode is not None:specification['explode']=explode
  self.parts.append({'id':identifier,'position':position,**specification});self.open('component',identifier,position=position,config={'vehiclePart':specification},**fields);self.model(identifier+'_visual',file);self.close()
 def collider(self,identifier,position,size,style='concrete',yaw=0):
  self.colliders.append({'id':identifier,'position':position,'size':size,'yaw':yaw});self.open('component',identifier,position=position,rotation=[0,yaw,0],config={'vehicleCollider':{'size':size,'restitution':.08,'friction':.7}});self.box(identifier+'_visual',[0,0,0],size,style);self.close()
 def finish(self):self.close();assert self.depth==0;return '\n'.join(self.lines)+'\n'

TELEMETRY=r"""// Live measurements from the native fixed-step mechanical simulation.
on onStart(ctx) { store elapsed = .12; }
on onUpdate(ctx, deltaSeconds) {
 elapsed = elapsed + deltaSeconds;
 if (elapsed >= .12) {
  elapsed = 0;
  let car = ctx.getVehicle();
  let speed = abs(car.speedKph);
  let roundedSpeed = speed - speed % 1;
  let damage = car.damage * 100;
  let roundedDamage = damage - damage % 1;
  let impulse = car.lastImpulse / 1000;
  let roundedImpulse = impulse - impulse % 1;
  let braking = car.brakingDistance;
  let roundedBraking = braking - braking % .1;
  ctx.setText("motor_telemetry", "MOTOR LAB / " + str(roundedSpeed) + " km/h / GEAR " + str(car.gear) + "\nDAMAGE " + str(roundedDamage) + "% / IMPACTS " + str(car.impacts) + "\nIMPULSE " + str(roundedImpulse) + " kN.s / BRAKE " + str(roundedBraking) + " m\nE seat | C view | R repair | B impact | T run");
  ctx.setText("car_dashboard", str(roundedSpeed) + " km/h  /  " + str(car.gear));
 }
}
"""
BUTTON=r"""on onInteract(ctx, event) { ctx.vehicleAction(ctx.config.action); }
"""
STYLE="""defaults {color:"#FFFFFF";opacity:1;wireframe:false;}
material white {color:"#DFE9E8";metalness:.35;roughness:.28;}
material paint {color:"#147A9B";metalness:.65;roughness:.23;}
material dark {color:"#12212A";metalness:.3;roughness:.45;}
material steel {color:"#83989E";metalness:.8;roughness:.35;}
material concrete {color:"#BECAC8";roughness:.90;}
material teal {color:"#29A9AF";metalness:.15;roughness:.4;}
material orange {color:"#F08F35";roughness:.5;}
material light {color:"#D5F6ED";emission:.8;}
material tail {color:"#EE3C2B";emission:.6;}
material label {color:"#DDEDEB";textBackground:false;}
material ink {color:"#15333D";textBackground:false;}
material dashboard {color:"#96ECD2";textBackground:true;emission:.30;}
"""

def create_scene():
 s=Scene();s.open('object','motor_lab',name='LINK / MOTOR LAB');s.open('component','proving_ground',raycast=False);s.model('track_surfaces','ground.glb');s.model('research_campus','campus.glb');s.close()
 s.collider('crash_wall',[0,1.1,-100],[11,2.2,2.2])
 for side in (-1,1):
  s.collider('crash_rail_'+('left' if side<0 else 'right'),[side*7.6,.55,-52],[.5,1.1,86]);s.collider('offset_barrier_'+('left' if side<0 else 'right'),[side*48,.85,-53],[11,1.7,1.5],yaw=side*25)
 config={'mass':1200,'engineForce':8500,'brakeForce':14500,'maxSpeed':65,'reverseSpeed':12,'wheelbase':2.7,'width':2.0,'length':4.8,'track':1.74,'wheelRadius':.34,'steerAngle':32,'grip':1.1,'drag':.38,'rollingResistance':.014,'boundsMin':[-200,0,-280],'boundsMax':[200,15,80],'crashStart':[0,0,-20],'brakeStart':[26,0,8],'crashHeading':0,'brakeHeading':0}
 s.open('component','test_car',name='L-01 / modular research coupe',position=[0,0,8],config={'vehicle':config})
 s.part('chassis','chassis.glb',[0,.25,0],'frame',260,60000,.07,False,[0,.45,0]);s.part('engine','engine.glb',[0,.54,-1.12],'engine',190,35000,.14,True,[0,1.25,-.9]);s.part('hood','hood.glb',[0,.72,-1.18],'body',32,6500,.42,True,[0,1.65,-.75]);s.part('rear_deck','rear-deck.glb',[0,.72,1.34],'body',36,8500,.35,True,[0,1.35,.95]);s.part('safety_cell','cabin.glb',[0,.76,.05],'frame',110,50000,.06,False,[0,1.30,.10]);s.part('cockpit','interior.glb',[0,.27,.02],'body',42,30000,.06,False,[0,.85,.1]);s.part('bumper_front','bumper.glb',[0,.48,-2.16],'body',18,8000,.55,True,[0,.35,-1.35]);s.part('bumper_rear','bumper.glb',[0,.48,2.16],'body',18,9000,.45,True,[0,.35,1.35],rotation=[0,180,0])
 for side,label in ((-1,'l'),(1,'r')):
  s.part('door_'+label,'door.glb',[side*.88,.58,.05],'body',28,12500,.30,True,[side*1.25,.65,0])
  for axle,z in (('front',-1.35),('rear',1.35)):
   suffix=('f' if axle=='front' else 'r')+label;s.part('suspension_'+suffix,'suspension.glb',[side*.63,.39,z],'suspension',18,24000,.18,True,[side*.85,.5,(-.4 if axle=='front' else .4)],rotation=[0,0,0 if side>0 else 180]);s.part('brake_'+suffix,'brake.glb',[side*.79,.34,z],'body',6,30000,.10,True,[side*1.12,.22,(-.42 if axle=='front' else .42)]);s.part('wheel_'+suffix,'wheel.glb',[side*.87,.34,z],'wheel',22,22000,.12,True,[side*1.55,.20,(-.62 if axle=='front' else .62)],axle=axle,side=side)
 for side,label in ((-1,'l'),(1,'r')):
  for end,z,style in (('head',-2.09,'light'),('tail',2.09,'tail')):
   identifier=end+'light_'+label;spec={'kind':'body','mass':2,'strength':4500,'crumple':.1,'detach':True,'explode':[side*1.0,.7,(-1.1 if z<0 else 1.1)]};s.parts.append({'id':identifier,'position':[side*.67,.69,z],**spec});s.open('component',identifier,position=[side*.67,.69,z],config={'vehiclePart':spec});s.box(identifier+'_visual',[0,0,0],[.38,.07,.055],style);s.close()
  identifier='sill_'+label;spec={'kind':'body','mass':14,'strength':18000,'crumple':.16,'detach':True,'explode':[side*1.25,.12,0]};s.parts.append({'id':identifier,'position':[side*.91,.28,.08],**spec});s.open('component',identifier,position=[side*.91,.28,.08],config={'vehiclePart':spec});s.box(identifier+'_visual',[0,0,0],[.085,.12,2.1],'dark');s.close()
 s.text('car_dashboard','0 km/h / N',[-.29,1.02,-.48],[.50,.15],'dashboard');s.close()
 s.open('component','telemetry_controller',script='scripts/telemetry.script',raycast=False);s.box('console_back',[0,2.9,16.6],[6.1,1.9,.12],'dark');s.text('motor_telemetry','MOTOR LAB / 0 km/h / GEAR 0\nDAMAGE 0% / IMPACTS 0\nIMPULSE 0 kN.s / BRAKE 0 m\nE seat | C view | R repair | B impact | T run',[0,2.9,16.51],[5.6,1.5],rotation=[0,180,0]);s.close()
 for identifier,action,x,label in [('reset_console','reset',-3.7,'RESET / REPAIR'),('inspect_console','inspect',3.7,'EXPLODED VIEW')]:
  s.open('component',identifier,position=[x,0,12],script='scripts/button.script',config={'action':action});s.box(identifier+'_base',[0,.55,0],[.70,1.1,.55],'dark');s.box(identifier+'_button',[0,1.15,0],[.64,.10,.51],'teal');s.text(identifier+'_label',label,[0,1.37,.29],[1.9,.24]);s.close()
 s.open('component','wayfinding',raycast=False);s.text('world_title','M O T O R   L A B',[-35,5.3,1.78],[25,1.1]);s.text('world_subtitle','LINK / L-01 PROVING GROUND',[-35,4.2,1.77],[23,.60]);s.text('start_sign','L-01 / MODULAR RESEARCH COUPE\n1200 kg | Mechanical driving model\nSelect car or press E to enter',[0,1.5,13.0],[3.8,.65]);s.text('crash_sign','01 / IMPACT LAB\nB : launch a controlled collision test',[0,4,-100.05],[10,1.1]);s.text('brake_sign','02 / ACCELERATION + BRAKING\nT : automatic run | R : reset',[26,4,-231],[15,1.1]);s.text('slalom_sign','03 / SLALOM',[-5,2,30],[7,.60]);s.text('loop_sign','04 / HANDLING CIRCUIT',[73,2,30],[10,.60])
 for i,(p,size) in enumerate([([0,4.1,-100.2],[11,1.5,.15]),([26,4.1,-231.2],[16,1.5,.15])]):s.box('sign_back_'+str(i),p,size,'dark')
 for i in range(12):s.model('slalom_cone_'+str(i),'cone.glb',[10+i*9,0,30+(3.2 if i%2 else -3.2)])
 for z in (-10,-40,-70):
  for side in (-1,1):s.model('impact_cone_'+str(z).replace('-','m')+'_'+str(side).replace('-','m'),'cone.glb',[side*5.8,0,z])
 s.close();s.close();text=s.finish();assert s.nodes<=500;return text,s

def main():
 builders=[('unit-box.glb',unit_box),('wheel.glb',wheels),('chassis.glb',chassis),('hood.glb',hood),('rear-deck.glb',rear_deck),('cabin.glb',cabin),('door.glb',door),('bumper.glb',bumper),('engine.glb',engine),('suspension.glb',suspension),('brake.glb',brake),('interior.glb',interior),('ground.glb',ground),('campus.glb',campus),('cone.glb',cone)]
 stats=[builder().save(ROOT/'models'/filename) for filename,builder in builders];environment=daylight(ROOT/'lighting/daylight.hdr');text,s=create_scene();write(ROOT/'scene.element',text);write(ROOT/'appearance.style',STYLE);write(ROOT/'scripts/telemetry.script',TELEMETRY);write(ROOT/'scripts/button.script',BUTTON)
 fields={'version':'0.1','id':'motor-lab','name':'LINK / MOTOR LAB','elements':'scene.element','style':'appearance.style','scripts':['scripts/telemetry.script','scripts/button.script'],'extensions':['models-v1','lighting-v1','vehicle-v1','input-v1'],'entry':{'position':[4.6,1.65,14.5],'target':[0,.7,8]},'environment':{'background':'#B1CAD3','grid':False,'fog':{'color':'#B1CAD3','start':240,'end':480},'lighting':{'sunDirection':[-.45,.70,.55],'sunColor':'#FFF0D8','sunIntensity':2.7,'skyColor':'#B3CEE3','groundColor':'#637768','ambientIntensity':.38,'exposure':1.0,'environmentMap':'lighting/daylight.hdr','environmentIntensity':.45,'shadow':{'enabled':True,'resolution':2048,'center':[0,1,-45],'extent':90,'bias':.0005,'normalBias':.007}}},'walk':{'min':[-190,0,-270],'max':[190,4,70],'eyeHeight':1.65,'speed':4.5},'views':[{'name':'L-01 arrival','position':[4.6,1.65,14.5],'target':[0,.7,8]},{'name':'Engineering view','position':[3.7,2.5,10.6],'target':[0,.8,8]},{'name':'Impact laboratory','position':[15,8,-81],'target':[0,.5,-98]},{'name':'Proving ground','position':[66,42,60],'target':[30,0,-100]}]}
 write(ROOT/'world.link','world {\n'+''.join('  '+k+': '+value(v)+';\n' for k,v in fields.items())+'}\n')
 manifest={'name':'MOTOR LAB','author':'Song Youngwoon','license':'Apache-2.0','source':'All meshes and sky are original procedural art generated by tools/generate_motor_lab.py; no external assets.','units':'metres, kilograms, seconds','nodes':s.nodes,'partCount':len(s.parts),'listedPartMassKg':sum(p['mass'] for p in s.parts),'parts':s.parts,'colliders':s.colliders,'testLaunches':{'crash':{'position':[0,0,-20],'yaw':0,'barrier':'crash_wall'},'accelerationBraking':{'position':[26,0,8],'yaw':0,'unobstructedToZ':-231}},'models':stats,'environment':environment,'limitations':['Planar real-time vehicle solver; not a finite-element crash or certified engineering model.','Cones, distant terrain and garage furnishings are visual; explicitly authored vehicleCollider components define physical obstacles.']}
 write(ROOT/'ASSET_SOURCE.json',json.dumps(manifest,ensure_ascii=False,indent=2)+'\n');assert len(stats)<=16 and sum(m['vertices'] for m in stats)<200000 and sum(m['triangles'] for m in stats)<200000
 print(json.dumps({'world':'motor-lab','nodes':s.nodes,'parts':len(s.parts),'models':len(stats),'uniqueVertices':sum(m['vertices'] for m in stats),'uniqueTriangles':sum(m['triangles'] for m in stats),'bytes':sum(m['bytes'] for m in stats)+environment['bytes']},ensure_ascii=False))
if __name__=='__main__':main()
