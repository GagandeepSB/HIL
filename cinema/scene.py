import bpy as B, math as M, random as R, sys, os
from mathutils import Vector
R.seed(22)
B.ops.wm.read_factory_settings(use_empty=True)
s=B.context.scene
s.render.engine='CYCLES'
p=B.context.preferences.addons['cycles'].preferences
p.compute_device_type='OPTIX'
p.get_devices()
for d in p.devices:
 d.use=d.type=='OPTIX'
 print(d.name,d.type,d.use)
s.cycles.device='GPU'
s.cycles.samples=12
s.cycles.use_denoising=True
s.cycles.max_bounces=4
s.render.resolution_x=2304;s.render.resolution_y=1296
s.render.resolution_percentage=int(os.getenv('RES','100'))
s.view_settings.view_transform='AgX'
s.view_settings.look='AgX - Medium High Contrast'
s.world=B.data.worlds.new('studio')
s.world.color=(.055,.09,.15)
def material(name,color,metal=.6,rough=.27,em=0):
 m=B.data.materials.new(name);m.use_nodes=True
 node=m.node_tree.nodes.get('Principled BSDF')
 for k,v in [('Base Color',(*color,1)),('Metallic',metal),('Roughness',rough),('Emission Color',(*color,1)),('Emission Strength',em)]:node.inputs[k].default_value=v
 return m
ink=material('ink',(.009,.014,.025),.5,.35)
steel=material('titanium',(.32,.37,.44),.92,.24)
silver=material('silver',(.73,.82,.9),.86,.19)
copper=material('copper',(.84,.31,.105),.88,.21)
gold=material('gold',(.95,.56,.15),.9,.2)
pcb=material('laminate',(.01,.084,.079),.24,.34)
blue=material('oxide',(.028,.09,.21),.58,.21)
die=material('silicon',(.045,.055,.105),.86,.14)
gray=material('ceramic',(.165,.19,.235),.35,.34)
mint=material('signal',(.012,.88,.83),.3,.18,4)
lit=material('lamp',(.55,.8,1),.2,.23,6)
amber=material('amber',(1,.28,.05),.5,.2,4)
cache={}
def box(x,y,z,w,h,d,m=ink,b=0):
 key=(w,h,d,m,b)
 if key not in cache:
  B.ops.mesh.primitive_cube_add(size=1)
  ob=B.context.object;ob.dimensions=(w,h,d)
  B.ops.object.transform_apply(location=False,rotation=False,scale=True)
  if b:
   mod=ob.modifiers.new('Edge','BEVEL');mod.width=b;mod.segments=3;mod.harden_normals=True
   B.ops.object.modifier_apply(modifier=mod.name)
  ob.data.materials.append(m);cache[key]=ob.data
 else:
  ob=B.data.objects.new('cell',cache[key]);s.collection.objects.link(ob)
 ob.location=(x,y,z)
 return ob
def light(loc,tar,power,size,color,width=None):
 a=B.data.lights.new('strip','AREA');a.energy=power;a.shape='RECTANGLE';a.size=size;a.size_y=width or size;a.color=color
 o=B.data.objects.new('softbox',a);s.collection.objects.link(o);o.location=loc;o.rotation_euler=(Vector(tar)-o.location).to_track_quat('-Z','Y').to_euler()
def aim(pos,target,lens=55,fstop=3.5):
 cam=B.data.cameras.new('macro');o=B.data.objects.new('camera',cam);s.collection.objects.link(o);s.camera=o
 o.location=pos;v=Vector(target)-o.location;o.rotation_euler=v.to_track_quat('-Z','Y').to_euler()
 cam.lens=lens;cam.dof.use_dof=True;cam.dof.focus_distance=v.length;cam.dof.aperture_fstop=fstop
def studio():
 light((-3,4,6),(0,0,0),1000,5,(.6,.82,1),1)
 light((5,2,2),(0,0,0),650,4,(.2,.65,1),1)
 light((-5,-2,3),(0,0,0),480,4,(1,.54,.24),.85)
 light((1,-3,7),(0,0,0),420,3,(.88,.95,1))
def atom():
 studio()
 B.ops.mesh.primitive_uv_sphere_add(segments=48,ring_count=24,radius=.275)
 master=B.context.object;master.data.materials.append(steel)
 for f in master.data.polygons:f.use_smooth=True
 master.hide_render=True
 B.ops.mesh.primitive_cylinder_add(vertices=16,radius=.047,depth=M.sqrt(3))
 bond=B.context.object;bond.hide_render=True;bond.data.materials.append(silver)
 for x in range(-10,11,2):
  for y in range(-8,13,2):
   for z in range(-6,7,2):
    if (x+y+z)%4:continue
    for k in (0,1):
     point=Vector((x+k,y+k,z+k))
     o=B.data.objects.new('Si',master.data);s.collection.objects.link(o);o.location=point
    for i,j,k in [(1,1,1),(1,-1,-1),(-1,1,-1),(-1,-1,1)]:
     v=Vector((i,j,k));o=B.data.objects.new('bond',bond.data);s.collection.objects.link(o);o.location=Vector((x,y,z))+v/2;o.rotation_euler=v.to_track_quat('Z','Y').to_euler()
 aim((3.5,-9.3,2.1),(0,0,0),59,.23)
def gate():
 studio()
 box(0,0,-.47,9,6,.8,blue,.06)
 for i in range(11):
  x=(i-5)*.75
  box(x,0,.12,.24,5.75,.48,steel,.018)
  for j in range(5):
   y=(j-2)*1.12
   box(x,y,.54,.47,.57,.6,blue,.035)
   box(x,y,.63,.35,.43,.78,copper,.025)
   box(x,y,1.2,.18,.23,.42,gold,.015)
 for j in range(5):
  y=(j-2)*1.12
  box(0,y+.54,.54,8.2,.19,.65,gray,.025)
  box(0,y,1.51,7.97,.25,.22,copper,.025)
  for i in range(-4,5,2):
   box(i*.75,y,1.83,.15,.15,.42,silver,.012)
 for i in range(-4,5,2):box(i*.75,0,2.1,.27,5.5,.24,gold,.025)
 aim((6,-8,4.6),(0,0,1.04),62,.53)
def litho():
 from PIL import Image,ImageDraw
 im=Image.new('RGB',(2048,2048),'#161d2c');d=ImageDraw.Draw(im)
 for x in range(0,2048,256):
  for y in range(0,2048,256):
   tone=R.choice(['#c37851','#7b838c','#9c5b3e','#71809c','#bd9357','#35628a'])
   d.rectangle((x+3,y+3,x+250,y+250),fill=tone)
   for q in range(70):
    i=x+R.randrange(8,200);j=y+R.randrange(8,208)
    d.rectangle((i,j,i+R.randrange(5,47),j+R.randrange(2,26)),fill=R.choice(['#433c41','#9b8174','#405062','#1f2634',tone]))
   for k in range(4):
    xx=x+8+(k%2)*122;yy=y+10+(k//2)*122
    for j in range(0,95,5):d.line((xx,yy+j,xx+98,yy+j),fill='#272736',width=2)
   for k in range(0,10,3):d.line((x+238+k,y+4,x+238+k,y+243),fill='#f0bf86',width=1)
 im.save('die.jpg',quality=96)
 m=material('mask',(.1,.2,.3),.68,.26)
 n=m.node_tree.nodes;l=m.node_tree.links
 t=n.new('ShaderNodeTexImage');t.image=B.data.images.load(os.path.abspath('die.jpg'))
 l.new(n.new('ShaderNodeTexCoord').outputs['Generated'],t.inputs['Vector'])
 l.new(t.outputs[0],n.get('Principled BSDF').inputs['Base Color'])
 return m
def package():
 mask=litho()
 box(0,0,-.52,17,14,.26,pcb,.055)
 box(0,0,-.27,7.5,6.9,.22,ink,.1)
 box(0,0,-.119,7.26,6.7,.084,pcb,.042)
 box(0,0,-.055,6.02,5,.05,gold,.02)
 box(0,0,.025,5.91,4.9,.16,steel,.025)
 box(0,0,.14,4.08,4.06,.19,die,.031)
 box(0,0,.245,4,3.97,.024,mask,.008)
 for i in (-1,1):
  for j in range(4):
   box(i*2.48,(j-1.5)*1.08,.152,.69,.98,.16,die,.018)
   for k in range(14):box(i*2.48,(j-1.5)*1.08+(k-6.5)*.063,.239,.58,.04,.013,blue)
  for j in range(64):
   x=(j-31.5)*.102
   for row in range(2):
    y=i*(2.72+row*.22)
    box(x,y,-.022,.073,.16,.09,gray,.01)
    for k in (-1,1):box(x,y+.066*k,-.021,.074,.036,.095,silver,.005)
  for j in range(40):
   y=(j-19.5)*.155
   box(3.43*i,y,-.074,.22,.052,.01,gold)
  for j in range(6):
   x=(j-2.5)*1.51
   box(x,i*4.8,-.265,1.23,1.97,.24,ink,.042)
   for k in range(10):box(x+(k-4.5)*.109,3.68*i,-.368,.031,.51,.015,copper)
  for j in range(14):
   y=(j-6.5)*.56
   box(4.48*i,y,-.25,.8,.44,.27,gray,.046)
   for k in range(4):
    box(5.17*i,y+(k-1.5)*.12,-.31,.31,.086,.13,ink,.01)
    box(5.32*i,y+(k-1.5)*.12,-.31,.067,.087,.14,steel)
  for j in range(180):
   x=(j-90)*.062
   box(x,6.1*i,-.377,.029,1.3,.012,gold if j%12==0 else steel)
def chip():
 studio();package();aim((4.1,-8.0,8.9),(0,0,0),54,1.2)
def macro():
 studio();package();aim((4.3,-4.2,2.1),(.35,-1.1,.16),67,.42)
def board():
 studio();package()
 for i in (-1,1):
  for j in range(5):
   x=i*(6.1+j*.47)
   box(x,0,-.2,.39,10,.31,ink,.04)
   box(x,0,.62,.081,9.8,1.52,pcb)
   for k in range(9):box(x-.08,(k-4)*1.03,.7,.125,.86,.96,die,.02)
   box(x,0,1.41,.16,9.89,.07,steel)
 aim((10,-14,10.8),(0,.1,0),54,2.2)
def rack():
 box(0,5,-.15,14,36,.25,steel)
 for i in range(36):
  for j in range(-2,3):
   box(j,i-12,-.011,.982,.98,.02,gray,.005)
 box(0,5,5.3,12,36,.13,ink)
 for i in [-1,1]:
  box(i*1.43,5,4.97,.063,34,.09,lit)
  for j in range(10):
   y=j*1.63-5
   box(3.25*i,y,2.35,2,1.59,4.7,ink,.04)
   box(2.219*i,y,2.32,.07,1.5,4.6,steel,.025)
   for k in range(22):
    z=.17+k*.201
    box(2.15*i,y,z,.09,1.4,.188,ink,.009)
    for a in range(5):
     box(2.088*i,y+(a-2)*.252,z,.06,.23,.128,gray,.008)
     box(2.044*i,y+(a-2)*.252,z,.03,.208,.077,ink)
     box(2.025*i,y+(a-2)*.252+.078,z,.014,.015,.029,R.choice([mint,amber,ink,ink]))
   box(2.097*i,y,4.52,.051,1.29,.032,lit)
  for j in range(6):light((i*.83,-4+3*j,4.82),(2.3*i,-4+3*j,1.55),95,2.5,(.44,.69,1),.22)
 for j in range(22):
  box(0,j-7,5.08,4.43,.14,.19,steel)
 box(0,11,2.6,9,.3,5.2,ink)
 aim((-.77,-5.6,1.76),(.5,7,2.3),23,2.1)
def wafer():
 studio()
 B.ops.mesh.primitive_cylinder_add(vertices=192,radius=5,depth=.057)
 B.context.object.data.materials.append(silver)
 m=litho()
 for i in range(-10,11):
  for j in range(-10,11):
   if (abs(i)+.5)**2+(abs(j)+.5)**2<109:
    box(i*.47,j*.47,.037,.46,.46,.024,m)
 box(0,0,-.28,40,40,.32,ink)
 aim((5,-9,6),(0,0,0),46,.95)
def server():
 studio();package()
 for i in [-1,1]:
  for j in range(42):box(i*4.32+j*.065-1.4,0,.57,.033,5.84,1.58,steel)
  for j in range(6):box(j*1.97-5,i*5.86,.43,1.86,1.23,1.22,ink,.046)
  box(8.3*i,0,.2,.13,16,2.6,steel)
 for j in range(8):
  x=j*2.01-7
  box(x,-7,.14,1.96,2,1.7,gray,.05)
  for k in range(12):box(x+(k-5.5)*.15,-8.01,.14,.085,.065,1.29,ink)
  box(x,-8.06,.55,.087,.065,.2,mint)
 aim((6,-19,10),(0,-1,0),47,2.4)
