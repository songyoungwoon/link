#!/usr/bin/env python3
# Copyright 2026 Song Youngwoon
# SPDX-License-Identifier: Apache-2.0
"""NEXUS: original procedural digital-world art. Python standard library only.

Re-run from any working directory: python tools/generate_nexus.py
No downloaded art, reference photographs, external model files, or runtime tools.
"""
from __future__ import annotations
from collections import defaultdict
from pathlib import Path
import hashlib
import json
import math
import random
import struct

ROOT = Path(__file__).resolve().parents[1] / 'native' / 'worlds' / 'nexus'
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
 def ring(self,mat,center,inner,outer,segments=96,angles=(0,0,0)):
  # An opaque annulus; use many geometric light strips instead of alpha fog.
  p=[];n=[];indices=[]
  for i in range(segments+1):
   angle=TAU*i/segments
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
  document={'asset':{'version':'2.0','generator':'LINK NEXUS original art 1.0','copyright':'Copyright 2026 Song Youngwoon. Apache-2.0.'},'scene':0,'scenes':[{'nodes':[0]}],'nodes':[{'name':self.name,'mesh':0}],'meshes':[{'name':self.name,'primitives':primitives}],'materials':self.materials,'buffers':[{'byteLength':len(data)}],'bufferViews':views,'accessors':accessors}
  if any('extensions' in value for value in self.materials):document['extensionsUsed']=['KHR_materials_unlit']
  body=json.dumps(document,separators=(',',':'),ensure_ascii=False).encode()
  body+=b' '*((-len(body))%4);data+=b'\0'*((-len(data))%4)
  blob=struct.pack('<III',0x46546c67,2,12+8+len(body)+8+len(data))+struct.pack('<II',len(body),0x4e4f534a)+body+struct.pack('<II',len(data),0x004e4942)+data
  assert len(blob)<16*1024*1024
  path.parent.mkdir(parents=True,exist_ok=True);path.write_bytes(blob)
  return {'file':path.name,'bytes':len(blob),'vertices':vertices,'triangles':triangles,'sha256':hashlib.sha256(blob).hexdigest()}

def palette(model):
 for args in [
  ('deck','#101B2C',.52,.50,None,False),('rail','#223044',.70,.35,None,False),('tower','#13213A',.45,.48,None,False),('facet','#26374D',.6,.42,None,False),
  ('cyan','#087B99',.05,.35,'#21DDFC',True),('cyan_dim','#07384B',.0,.7,'#087D9A',True),('violet','#4827AD',.05,.4,'#8B60E6',True),('violet_dim','#1F1A44',.0,.7,'#4A3182',True),
  ('white','#779DAF',0,.6,'#C7EFFA',True),('gold','#92734E',0,.6,'#CFAF73',True),('planet','#133B52',.0,.85,None,False),('star','#3D6D9D',0,.7,'#5D94C4',True),('black','#040911',0,.9,None,True)]:model.material(*args)

def architecture():
 m=Model('NEXUS arrival architecture');palette(m)
 # A single continuous flat landing prevents fake holes underneath a VR walker.
 m.box('deck',(0,-.45,-2),(42,.9,58))
 m.box('rail',(0,-1.08,-2),(43.2,.42,59.2))
 for x in (-20.7,20.7):
  m.box('facet',(x,.12,-2),(.34,.24,58));m.box('cyan_dim',(x,.26,-2),(.055,.035,57.4))
 for z in (-30.7,26.7):m.box('facet',(0,.12,z),(41.2,.24,.34))
 # Broad ceremonial path and three nested light rings anchor human scale.
 m.box('facet',(0,.008,1.5),(8,.016,45))
 for x in (-4.03,4.03):
  m.box('cyan',(x,.025,1.0),(.035,.014,45))
  m.box('cyan_dim',(x*1.12,.023,1.0),(.018,.012,45))
 for z in range(-25,27,4):
  m.box('rail',(0,.025,z),(7.8,.016,.024))
  for side in (-1,1):m.box('cyan_dim',(side*12.4,.018,z),(15.8,.013,.015))
 for x in range(-18,19,4):
  if abs(x)>4:m.box('cyan_dim',(x,.019,-2),(.015,.014,56))
 for radius,material in [(5.8,'cyan_dim'),(6.3,'rail'),(7.1,'violet_dim')]:m.ring(material,(0,.031,13),radius,radius+.028,128)
 # Circuit branches break the grid into intentional data paths.
 rng=random.Random(641204)
 for side in (-1,1):
  for i in range(17):
   z=23-i*2.9;x=side*rng.uniform(6,16);length=rng.uniform(1.2,4)
   m.box('cyan_dim',(x,.026,z),(length,.012,.022))
   m.box('cyan_dim',(x+side*length/2,.026,z-.5),(.022,.012,1))
   if i%3==0:m.box('cyan',(x+side*length/2,.03,z-1),(.12,.02,.12))
 # The portal has heavy technical feet, not a weightless glowing icon.
 for side in (-1,1):
  m.box('rail',(side*8.8,.42,-18),(4, .84,5.6))
  m.box('facet',(side*8.8,1.2,-18),(2.8,1.55,3.4))
  m.box('cyan',(side*8.8,2.0,-16.25),(2.7,.07,.06))
  m.beam('rail',(side*8.8,1.0,-18),(side*9.45,7,-18),.8,1.5)
  m.beam('violet_dim',(side*9.2,1,-17.18),(side*9.8,7,-17.18),.08,.04)
 # Distant data city, tiered with scale and perspective. No restricted assets.
 for side in (-1,1):
  for layer in range(3):
   for i in range(11):
    x=side*(27+layer*16+rng.uniform(-2.5,3.0));z=25-i*13-layer*9
    h=rng.uniform(9,28)+layer*7;width=rng.uniform(2,5);depth=rng.uniform(3,7)
    m.box('tower',(x,h/2-7,z),(width,h,depth))
    m.box('facet',(x+side*.1,h-7.05,z),(width+.15,.16,depth+.15))
    m.box('cyan_dim' if (i+layer)%3 else 'violet_dim',(x-side*(width/2+.018),h/2-7,z-depth/2-.02),(.045,h*.88,.045))
    for level in range(1,5):
     yy=-7+h*(level/5)
     m.box('cyan_dim' if level%3 else 'violet_dim',(x,yy,z+depth/2+.015),(width*.76,.025,.025))
    if (i+layer)%4==0:
     m.box('white',(x,h-6.8,z),(.11,.2,.11))
 # Arcing data highways frame the hero without alpha accumulation.
 for side in (-1,1):
  for route in range(3):
   points=[]
   for i in range(33):
    t=i/32;x=side*(20+route*5+11*math.sin(t*math.pi));y=3+route*3+14*math.sin(t*math.pi*.9);z=20-t*102
    points.append((x,y,z))
   for a,b in zip(points,points[1:]):m.beam('cyan_dim' if route%2==0 else 'violet_dim',a,b,.055)
 # Suspended deck underside layers reveal depth from the far platform.
 for side in (-1,1):
  for i in range(6):m.box('tower',(side*(9+i*.5),-2.5-i*.9,-16+i*6),(4.5,1.5,3.5))
 return m

def portal_ring():
 m=Model('Segmented luminous portal ring');palette(m)
 m.torus('rail',(0,0,0),9.4,.32,128,10)
 m.torus('cyan',(0,0,.29),9.12,.045,128,6)
 m.torus('white',(0,0,.33),9.46,.022,128,5)
 for i in range(32):
  a=i/32*TAU
  p=(math.cos(a)*9.48,math.sin(a)*9.48,.41)
  m.box('facet',p,(.58,.18,.16),(0,0,math.degrees(a)))
  if i%4!=0:m.box('cyan',add(p,(0,0,.09)),(.30,.035,.035),(0,0,math.degrees(a)))
 for start in (.12,1.87,3.62,5.37):m.torus('violet',(0,0,-.02),9.85,.07,24,6,begin=start,end=start+1.05)
 return m

def inner_ring():
 m=Model('NEXUS inner data halo');palette(m)
 for i in range(16):
  a=i*TAU/16
  m.torus('cyan_dim',(0,0,0),8.58,.055,10,6,begin=a,end=a+.27)
  m.torus('cyan',(0,0,.03),8.48,.025,10,5,begin=a+.02,end=a+.24)
  p=(math.cos(a)*8.8,math.sin(a)*8.8,.02)
  m.box('gold' if i%4==0 else 'white',p,(.22,.07,.055),(0,0,math.degrees(a)))
 return m

def cosmos():
 m=Model('NEXUS digital firmament');palette(m)
 m.sphere('planet',(44,34,-88),21,64,32)
 # World-space latitudinal circuit lines make the planet recognizably digital.
 for latitude in (-.65,-.35,0,.35,.65):
  y=34+latitude*21;r=21*math.sqrt(1-latitude*latitude)+.07
  m.torus('cyan_dim',(44,y,-88),r,.035,96,5,angles=(90,0,0))
 # orbital trails and a small far moon are restrained secondary focal points.
 for r,mat,tube in [(29,'cyan_dim',.10),(29.35,'violet_dim',.12),(35,'violet_dim',.035)]:m.torus(mat,(44,34,-88),r,tube,144,5,angles=(67,-12,20))
 m.sphere('planet',(-45,48,-115),7.5,32,16)
 rng=random.Random(867140)
 for i in range(330):
  # Small emissive diamond stars; actual geometry retains stereo depth.
  x=rng.uniform(-150,150);y=rng.uniform(18,105);z=rng.uniform(-175,-75)
  radius=rng.uniform(.035,.11)
  m.box('star' if i%7 else 'white',(x,y,z),(radius,radius,radius))
 # A sequence of quiet horizon nodes, not a moving star backdrop.
 for i in range(18):
  x=-90+i*10.6;z=-140+math.sin(i*.54)*5
  m.box('violet_dim',(x,1.5,z),(.07,9+(i%4)*2,.07))
 return m

def orbit_ring():
 m=Model('Near-field orbital sculpture');palette(m)
 for r,material,tube in [(3.8,'cyan',.035),(4.05,'violet_dim',.06),(4.4,'rail',.10)]:m.torus(material,(0,0,0),r,tube,96,6,angles=(22,0,0))
 for i in range(12):
  a=i/12*TAU;m.box('white',(math.cos(a)*3.8,math.sin(a)*3.8,0),(.12,.12,.12))
 return m

def digital_sky(path):
 # Original equirectangular radiance field: quiet cyan/violet curtains.
 # Use valid Radiance scanline literal packets, not a photograph or backdrop quad.
 width,height=512,256
 blob=bytearray(f'#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y {height} +X {width}\n'.encode('ascii'))
 for y in range(height):
  latitude=math.pi*(.5-(y+.5)/height)
  row=[]
  for x in range(width):
   phi=TAU*((x+.5)/width-.5)
   center=.13+.17*math.sin(2*phi+.8)+.055*math.sin(7*phi-.4)
   curtain=math.exp(-((latitude-center)/.12)**2)
   haze=math.exp(-((latitude-.12)/.48)**2)
   texture=.62+.22*math.sin(17*phi+latitude*13)+.12*math.sin(37*phi-latitude*9)
   violet=.5+.5*math.sin(2*phi-1.3)
   strength=curtain*texture
   rgb=(.0007+haze*.0018+strength*(.010+.025*violet),
        .0020+haze*.0035+strength*(.019-.010*violet),
        .0060+haze*.0070+strength*(.047+.020*violet))
   maximum=max(rgb)
   mantissa,exponent=math.frexp(maximum)
   scale=mantissa*256/maximum
   row.append(tuple(max(0,min(255,int(c*scale))) for c in rgb)+(exponent+128,))
  blob.extend((2,2,width>>8,width&255))
  for channel in range(4):
   values=bytes(pixel[channel] for pixel in row)
   for start in range(0,width,128):
    packet=values[start:start+128];blob.append(len(packet));blob.extend(packet)
 path.parent.mkdir(parents=True,exist_ok=True);path.write_bytes(blob)
 return {'file':'lighting/'+path.name,'bytes':len(blob),'width':width,'height':height,'sha256':hashlib.sha256(blob).hexdigest(),'source':'Original analytic cyan/violet radiance field; generated offline.'}

def write(path,text):path.parent.mkdir(parents=True,exist_ok=True);path.write_text(text,encoding='utf-8',newline='\n')
def value(v):return json.dumps(v,separators=(',',':'),ensure_ascii=False)
class Scene:
 def __init__(self):self.lines=['scene {'];self.depth=1;self.nodes=0
 def open(self,kind,node_id,**fields):
  self.lines.append('  '*self.depth+kind+' '+node_id+' {');self.depth+=1;self.nodes+=1
  for key,v in fields.items():self.field(key,v)
 def field(self,key,v):self.lines.append('  '*self.depth+key+': '+value(v)+';')
 def close(self):self.depth-=1;self.lines.append('  '*self.depth+'}')
 def element(self,name,geometry,style=None,position=None,**fields):
  self.open('element',name,geometry=geometry)
  if style:self.field('style',style)
  if position is not None:self.field('position',position)
  for k,v in fields.items():self.field(k,v)
  self.close()
 def model(self,name,file,position=None,**fields):self.element(name,{'type':'model','source':'models/'+file},position=position,**fields)
 def box(self,name,style,position,size,**fields):self.element(name,{'type':'box','size':size},style,position,**fields)
 def text(self,name,text,position,size,**fields):self.element(name,{'type':'plane','size':size},'label',position,text=text,raycast=False,**fields)
 def finish(self):self.close();assert self.depth==0;return '\n'.join(self.lines)+'\n'

def create_scene():
 s=Scene();s.open('object','nexus',name='LINK / NEXUS')
 s.open('component','nexus_architecture',raycast=False)
 s.model('nexus_deck','architecture.glb');s.model('nexus_cosmos','cosmos.glb');s.close()
 s.open('component','nexus_intro',script='scripts/intro.script',state={'ready':False,'phase':0})
 s.text('arrival_eyebrow','L I N K   /   N E X U S',[0,3.25,8],[6.7,.6])
 s.text('arrival_title','EVERY WORLD. ONE LINK.',[0,2.50,8.05],[7.2,.6])
 s.text('arrival_subtitle','THE NEXT WORLD IS ALREADY WAITING.',[0,1.90,8.1],[6.8,.34])
 s.box('arrival_signal','scan',[0,.045,24],[8,.012,.065],raycast=False)
 s.close()
 s.open('component','portal_outer',position=[0,9.8,-18],script='scripts/orbit.script',config={'axis':2,'speed':1.2})
 s.model('portal_outer_model','portal-ring.glb',raycast=False);s.close()
 s.open('component','portal_inner',position=[0,9.8,-17.88],script='scripts/orbit.script',config={'axis':2,'speed':-2.1})
 s.model('portal_inner_model','inner-ring.glb',raycast=False);s.close()
 s.open('component','planet_orbit',position=[-15,11,-4],rotation=[0,20,12],script='scripts/orbit.script',config={'axis':1,'speed':2.0})
 s.model('planet_orbit_model','orbit.glb',raycast=False)
 s.element('orbit_core',{'type':'sphere','radius':.85},'core',position=[0,0,0],raycast=False)
 s.close()
 # Suspended transparent aperture: two light sheets, not dozens of fake fog layers.
 s.open('component','nexus_gate',position=[0,0,-18],script='scripts/gate.script',state={'interactions':0,'charged':False})
 s.element('gate_touch_core',{'type':'plane','size':[5,4.0]},'gate',position=[0,2.0,.08])
 s.text('gate_label','WALK THROUGH THE LIGHT',[0,5.4,.30],[5.8,.44])
 s.text('gate_destination','HELLO WORLD',[0,4.82,.30],[4.2,.36])
 for i in range(9):
  z=.15+i*.012
  s.box('gate_scan_'+str(i),'scan',[0,1.0+i*.43,z],[5,.012,.016],raycast=False)
 s.close()
 # Low profile light guides, binary data stelae, and slowly drifting packets.
 for side in (-1,1):
  for i in range(7):
   z=20-i*6.7;x=side*7
   s.open('component','beacon_'+str(side).replace('-','m')+'_'+str(i),position=[x,0,z],raycast=False)
   s.box('beacon_base_'+str(side).replace('-','m')+'_'+str(i),'metal',[0,.22,0],[.75,.44,.75])
   s.box('beacon_light_'+str(side).replace('-','m')+'_'+str(i),'cyan',[0,.46,0],[.56,.025,.56])
   s.close()
 for i in range(12):
  side=-1 if i%2==0 else 1;x=side*(8.5+(i%3)*1.5);y=3.5+(i%4)*1.5;z=17-(i//2)*6.4
  s.open('component','dataflow_'+str(i),position=[x,y,z],script='scripts/packet.script',config={'x':x,'y':y,'z':z,'phase':i*.62},raycast=False)
  s.box('packet_'+str(i),'packet',[0,0,0],[.16,.48,.16],rotation=[0,0,45])
  s.box('packet_trace_'+str(i),'trace',[0,-.64,0],[.018,.65,.018])
  s.close()
 # Ground-level identity/plaque is angled only by perspective, not viewer attached.
 s.open('component','arrival_wayfinding',raycast=False)
 s.text('arrival_guide','A NEW CONNECTION BEGINS',[0,.035,17.5],[7,.44],rotation=[-90,0,0])
 s.text('arrival_controls','WALK FORWARD   /   FOLLOW THE SIGNAL',[0,.035,16.8],[6.7,.30],rotation=[-90,0,0])
 s.close();s.close()
 text=s.finish();assert s.nodes<500
 return text,s.nodes

INTRO='''
// World-local materialization. Ground and viewer remain stationary.
on onStart(ctx) {
 store elapsed = 0;
 store finished = false;
 ctx.setState({ready:false,phase:0});
 ctx.setTransform("portal_inner",{scale:[.86,.86,.86]});
 ctx.setStyle("portal_outer_model",{opacity:.035});
 ctx.setStyle("portal_inner_model",{opacity:.025});
 ctx.setStyle("nexus_cosmos",{opacity:.04});
 ctx.setStyle("planet_orbit_model",{opacity:.04});
 ctx.setStyle("arrival_eyebrow",{opacity:0});
 ctx.setStyle("arrival_title",{opacity:0});
 ctx.setStyle("arrival_subtitle",{opacity:0});
 for (let i of range(7)) {
  ctx.setStyle("beacon_light_m1_" + str(i),{emission:0,opacity:.15});
  ctx.setStyle("beacon_light_1_" + str(i),{emission:0,opacity:.15});
 }
}
on onUpdate(ctx,deltaSeconds) {
 if (!finished) {
  elapsed = min(6,elapsed + deltaSeconds);
  let phase = min(1,elapsed / 6);
  let eased = phase * phase * (3 - 2 * phase);
  let distant = min(1,max(0,(elapsed - .4) / 3.8));
  let outer = min(1,max(0,(elapsed - 1.2) / 4.2));
  let inner = min(1,max(0,(elapsed - .7) / 4.6));
  let title = min(1,max(0,(elapsed - 2.0) / 2.8));
  let size = .86 + .14 * eased;
  ctx.setTransform("portal_inner",{scale:[size,size,size]});
  ctx.setStyle("portal_outer_model",{opacity:.035 + .965 * outer});
  ctx.setStyle("portal_inner_model",{opacity:.025 + .975 * inner});
  ctx.setStyle("nexus_cosmos",{opacity:.04 + .96 * distant});
  ctx.setStyle("planet_orbit_model",{opacity:.04 + .96 * distant});
  ctx.setStyle("arrival_eyebrow",{opacity:title * .9});
  ctx.setStyle("arrival_title",{opacity:title * .96});
  ctx.setStyle("arrival_subtitle",{opacity:title * .82});
  ctx.setTransform("arrival_signal",{position:[0,.045,24 - 43 * eased]});
  ctx.setStyle("arrival_signal",{opacity:.7 * (1 - phase)});
  for (let i of range(7)) {
   let light = min(1,max(0,(elapsed - i * .5) / .9));
   ctx.setStyle("beacon_light_m1_" + str(i),{emission:light,opacity:.15 + .85 * light});
   ctx.setStyle("beacon_light_1_" + str(i),{emission:light,opacity:.15 + .85 * light});
  }
  ctx.setState({ready:phase >= 1,phase:phase});
  if (phase >= 1) { finished = true; }
 }
}
'''
ORBIT='''
on onStart(ctx) { store angle = 0; }
on onUpdate(ctx,deltaSeconds) {
 angle = (angle + ctx.config.speed * deltaSeconds) % 360;
 if (ctx.config.axis == 2) { ctx.setTransform({rotation:[0,0,angle]}); }
 else { ctx.setTransform({rotation:[22,angle,12]}); }
}
'''
PACKET='''
on onStart(ctx) { store elapsed = ctx.config.phase; }
on onUpdate(ctx,deltaSeconds) {
 elapsed = (elapsed + deltaSeconds * .20) % 4;
 let wave = 1 - abs(elapsed - 2) / 2;
 let drift = wave * wave * (3 - 2 * wave);
 ctx.setTransform({position:[ctx.config.x,ctx.config.y + drift * .55,ctx.config.z - drift * .45],rotation:[0,elapsed * 22,0]});
}
'''
GATE='''
on onStart(ctx) {
 store timer = 0;
 ctx.setStyle("gate_label",{opacity:0});
 ctx.setStyle("gate_destination",{opacity:0});
}
on onInteract(ctx,event) {
 ctx.setState({charged:true,interactions:ctx.getState().interactions + 1});
 ctx.setStyle("gate_touch_core",{color:"#4BDFF4",opacity:.18,emission:.8});
 ctx.setText("gate_label","CONNECTION READY");
 ctx.setText("gate_destination","STEP THROUGH TO HELLO WORLD");
 ctx.log("NEXUS connection ready: walk through the portal");
}
on onUpdate(ctx,deltaSeconds) {
 let viewer = ctx.getViewer();
 let proximity = min(1,max(0,(12 - viewer.position[2]) / 10));
 ctx.setStyle("gate_label",{opacity:proximity * .9});
 ctx.setStyle("gate_destination",{opacity:proximity * .85});
 timer = (timer + deltaSeconds * .10) % 2;
 let wave = 1 - abs(timer - 1);
 for (let i of range(9)) {
  ctx.setTransform("gate_scan_" + str(i),{position:[0,.6 + i * .43 + wave * .40,.15 + i * .012]});
 }
}
'''
STYLE='''defaults { color:"#FFFFFF"; opacity:1; wireframe:false; }
material metal { color:"#17273B"; roughness:.48; metalness:.6; }
material cyan { color:"#2DC7E8"; emission:1.0; }
material core { color:"#176D92"; emission:.6; metalness:.35; roughness:.3; }
material packet { color:"#71C8EC"; emission:.8; }
material trace { color:"#174C6D"; emission:.5; }
material label { color:"#C9E7EF"; textBackground:false; opacity:.9; }
material gate { color:"#19A9D1"; opacity:.11; emission:.65; }
material scan { color:"#49CEF4"; opacity:.32; emission:.7; }
'''

def main():
 stats=[]
 environment=digital_sky(ROOT/'lighting'/'lattice-sky.hdr')
 for filename,builder in [('architecture.glb',architecture),('portal-ring.glb',portal_ring),('inner-ring.glb',inner_ring),('cosmos.glb',cosmos),('orbit.glb',orbit_ring)]:
  stats.append(builder().save(ROOT/'models'/filename))
 scene,nodes=create_scene();write(ROOT/'scene.element',scene)
 write(ROOT/'appearance.style',STYLE)
 for name,script in [('intro',INTRO),('orbit',ORBIT),('packet',PACKET),('gate',GATE)]:write(ROOT/'scripts'/(name+'.script'),script.lstrip())
 fields={'version':'0.1','id':'nexus','name':'LINK / NEXUS','elements':'scene.element','style':'appearance.style','scripts':['scripts/intro.script','scripts/orbit.script','scripts/packet.script','scripts/gate.script'],'extensions':['models-v1','lighting-v1'],'entry':{'position':[0,1.65,23],'target':[0,7,-18]},'environment':{'background':'#030913','grid':False,'fog':{'color':'#030913','start':125,'end':245},'lighting':{'sunDirection':[-.4,.8,.55],'sunColor':'#B4D8F4','sunIntensity':.9,'skyColor':'#6596CF','groundColor':'#0C172D','ambientIntensity':.6,'exposure':.95,'environmentMap':'lighting/lattice-sky.hdr','environmentIntensity':.18,'shadow':{'enabled':False},'points':[{'position':[0,5,-14],'color':'#2BCDF4','intensity':14,'range':16},{'position':[-13,8,-3],'color':'#7754CB','intensity':20,'range':18}]}},'walk':{'min':[-20,0,-26],'max':[20,4,25],'eyeHeight':1.65,'speed':3.4},'views':[{'name':'Arrival','position':[0,1.65,23],'target':[0,7,-18]},{'name':'At the threshold','position':[0,1.65,-8],'target':[0,9,-18]},{'name':'The Lattice','position':[17,3,7],'target':[-2,7,-18]}],'portals':[{'id':'nexus_portal','address':'/hello-world','position':[0,2,-18],'size':[5,4,1.2]}]}
 write(ROOT/'world.link','world {\n'+''.join('  '+k+': '+value(v)+';\n' for k,v in fields.items())+'}\n')
 write(ROOT/'ASSET_SOURCE.json',json.dumps({'name':'NEXUS','author':'Song Youngwoon','license':'Apache-2.0','source':'Original meshes generated by tools/generate_nexus.py; no external art assets.','nodes':nodes,'models':stats,'environment':environment},ensure_ascii=False,indent=2)+'\n')
 print(json.dumps({'world':'nexus','nodes':nodes,'models':stats,'totalTriangles':sum(s['triangles'] for s in stats)},ensure_ascii=False))
if __name__=='__main__':main()
