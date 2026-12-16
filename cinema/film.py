from cinema.cut import texts, order, lens, starts, total, domains, stamp
from pathlib import Path
import json
import os
import cv2 as cv, numpy as np,moderngl as gl,subprocess as sp,sys
from PIL import Image,ImageFont,ImageDraw
from functools import lru_cache
W,H=1920,1080
C=gl.create_standalone_context(backend='egl')
P=C.program(vertex_shader="""#version 330
out vec2 uv;
void main(){vec2 xy=vec2((gl_VertexID<<1)&2,gl_VertexID&2);uv=xy;gl_Position=vec4(xy*2-1,0,1);}""",fragment_shader="""#version 330
in vec2 uv;out vec4 frag;
uniform sampler2D a,b,flow,ink;
uniform float phase,t,fade,contrast,progress,bar,swipe,offset;
void main(){
vec2 u=uv; vec2 co=(u-vec2(.56,.5))*(.995-.08*t)+vec2(.56,.5);
vec2 v=texture(flow,co).xy/vec2(960,540);
vec3 col=mix(texture(a,co-phase*v).rgb,texture(b,co+(1-phase)*v).rgb,phase);
col=pow(col,vec3(1.13))*vec3(.91,.95,.99);
float shade=smoothstep(.29,1.,u.x);
col=mix(vec3(.018,.028,.044),col, mix(.08+.64*shade,.45+.38*shade,contrast));
if (bar< -1.5)col*=1.-.70*smoothstep(.34,.54,u.y)*(1.-smoothstep(.76,.95,u.y));col*=1.-.69*smoothstep(.69,1.,u.y)-.48*(1.-smoothstep(.0,.27,u.y));
if (bar< -1.5)col*=1.-.70*smoothstep(.34,.54,u.y)*(1.-smoothstep(.76,.95,u.y));col*=1.-.6*dot(u-.5,u-.5);
if (bar>=0. && u.y>.694 && u.y<.714 && u.x>.058 && u.x<.58) {
float x=(u.x-.058)/.522;col=x>swipe ? vec3(.23,.27,.31) : x<bar?vec3(.55,.9,.84):vec3(1.,.37,.16);}
vec4 fg=texture(ink,u-vec2(0,offset));col=mix(col,fg.rgb,fg.a);
if (u.y>.996 && u.x<progress)col=vec3(.97,.45,.2);
frag=vec4(col*fade,1.);
}""")
V=C.vertex_array(P,[]);target=C.simple_framebuffer((W,H),components=3);target.use()
for i,k in enumerate(['a','b','flow','ink']):P[k].value=i
def tex(size,n,kind='f1'):
 x=C.texture(size,n,dtype=kind);x.repeat_x=x.repeat_y=False;return x
a,b,flow,ink=tex((W,H),3),tex((W,H),3),tex((960,540),2,'f2'),tex((W,H),4)
for i,x in enumerate([a,b,flow,ink]):x.use(i)
cases=json.load(open('cases.json'));runs=json.load(open('results.json'))['runs']
pins = [int(row[1]) for row in json.loads(Path('pins.json').read_text())['clean']]
WHITE='#fcf9f1';SILVER='#c0cbd0';RUST='#ff8152';MINT='#91ebcf';DARK='#07111c'
@lru_cache(None)
def font(size,kind):
 return ImageFont.truetype(str(Path(__file__).parent / 'fonts' / 'Liberation')+dict(r='Sans-Regular',b='Sans-Bold',i='Serif-Italic',s='Serif-Regular',m='Mono-Regular')[kind]+'.ttf',size)
def title(x,y,words,size=38,kind='r',color=WHITE,width=1760):
 f=font(size,kind)
 while f.getlength(words)>width:size-=1;f=font(size,kind)
 d.text((x,y),words,font=f,anchor='ls',fill=color)
def line(x,y,x2,y2,color,w=2):d.line((x,y,x2,y2),fill=color,width=w)
def label(x,y,words,color=SILVER,size=25):title(x,y,words,size,'m',color)
def pretty(s):
 s=s.replace('-',' ').replace('_',' ')
 return ' '.join({'cpu':'CPU','pcie':'PCIe','dma':'DMA','gpu':'GPU','io':'I/O','ecc':'ECC','ras':'RAS','rom':'ROM','dvfs':'DVFS','os':'OS','qos':'QoS','irq':'IRQ','mmu':'MMU','opp':'OPP','pll':'PLL','msi':'MSI','dram':'DRAM','isr':'ISR','nak':'NAK'}.get(v,v) for v in s.split())
def quantity(n, key):
 s=pretty(key)
 if n==1:
  words=s.split()
  if words[-1].endswith('s'):words[-1]=words[-1][:-1]
  s=' '.join(words)
 return f"{n:,}  {s}"
def cap(s):
 s=pretty(s);return s[0].upper()+s[1:]
def letter(x,y,s):
 for j,g in enumerate(s):title(x+j*22,y,g,26,'m',WHITE)
def bits(value,mark):
 for k in range(32):
  x=110+46*k+(k//4)*22
  col=RUST if k==23 and mark else WHITE if value>>(31-k)&1 else '#b0bdc5'
  title(x,704,str((value>>(31-k))&1),50,'m',col)
  if k==23 and mark:line(x-1,726,x+29,726,RUST,5)
def bg(i,u):
 if i in domains:
  k=domains.index(i);n=int(u*3)
  return [['gate','macro','149116909','chip','149116920','wafer','149116922'][k%7],['149116927','board','149116929','149116930','server'][k%5],['rack','server','124451794','board','124451833','119231238'][k%6]][n]
 return {40:'149116929',41:'149116909',42:'chip',43:'gate',44:'board',45:'macro',46:'wafer',47:'149116927',48:'124451794',49:'rack',50:'119231238',51:'149116925',26:'chip',27:'server',60:'149116930'}[i]
def overlay(i,step,photo):
 global d
 page=Image.new('RGBA',(W,H));d=ImageDraw.Draw(page)
 k,h,v=texts[i];lab='PICOSOC   /   RTL SIMULATION'
 if i in domains:lab='SYNTHETIC FIXTURE   /   VALIDATOR REPLAY'
 elif i==51:lab='PICORV32   /   RTL REPLAY'
 elif i in (48,26,27,49):lab='TRANSACTION MODEL   /   SIMULATED  1.000 s'
 elif i in (47,50,60):lab='HIL    /    SILICON TO SERVICE'
 letter(108,91,'ONE BIT');line(310,80,365,80,RUST,4);label(392,90,lab,WHITE,25)
 source='ILLUSTRATION   /   '+dict(gate='INTERCONNECT',chip='DIE + PACKAGE',macro='DIE DETAIL',wafer='WAFER',board='BOARD',rack='RACK AISLE',server='SERVER')[photo] if not photo.isnumeric() else ('PHOTO   /   DEC ALPHA 21066   ·   M. BOER' if photo.startswith('149') else 'PHOTO   /   FRONTIER   ·   OAK RIDGE')
 label(110,1011,source,SILVER,23);label(1610,1011,stamp(starts[i])+' / '+stamp(total),SILVER,22)
 if i in domains:
  j=step//2;bad=step%2;r=cases[k][j];s=r['sample']
  label(110,225,'DOMAIN   %02d   /   17'%(domains.index(i)+1),RUST,29)
  title(105,345,h,104,'s',WHITE,1280)
  for n,ph in enumerate(['PRE-SILICON','POST-SILICON','PLATFORM']):
   x=112+n*335;line(x,427,x+298,427,WHITE if n==j else '#53606a',4)
   label(x,483,ph,WHITE if n==j else '#9da9b3',27)
  title(110,594,cap(r['scenario']),59,'b',WHITE,1040)
  label(112,667,quantity(s[r["attempted"]],r["attempted"])+"   /   "+quantity(s[r["completed"]],r["completed"]),WHITE,30)
  if r['metric']:label(112,727,pretty(r['metric'])+'   '+str(s[r['metric']])+'    ·    range  '+str(r['limits'][0])+' – '+str(r['limits'][1]),SILVER,27)
  elif 'events' in s:label(112,727,'  >  '.join(pretty(x) for x in s['events'][0]),SILVER,27)
  else:label(112,727,'Completion count must equal attempts',SILVER,27)
  color=RUST if bad else MINT
  title(110,853,'Rejected' if bad else 'Accepted',60,'i',color)
  label(390,850,pretty(r['errors'])+' = '+str(bad)+('   /   injected' if bad else '   /   baseline'),WHITE,30)
  return page
 if i==40:
  title(102,389,'One bit.',182,'i')
  label(115,480,'A SILICON VALIDATION FILM',WHITE,32)
  label(111,677,'EXPECTED    ABCDEF07',WHITE,56)
  if step:label(111,764,'OBSERVED    ABCDEE07',RUST,56)
 elif i==41:
  title(103,365,'The smallest difference',95,'s')
  label(110,535,'0xABCDEF07   XOR   0x00000100',WHITE,48)
  bits(0xabcdee07 if step else 0xabcdef07,step);label(111,814,'BIT 8     /     1 -> 0' if step else '32 BITS     /     INPUT WORD',RUST,32)
 elif i==45:
  title(103,333,'Read the wire',106,'s')
  label(110,437,'UART TX     /     15 CLOCKS PER BIT     /     LSB FIRST',WHITE,28)
  for j,bit in enumerate(['START','1','1','1','0','0','0','0','0','STOP']):
   x=110+j*164;line(x,518,x,734,'#75818a',2);label(x+21,790,bit,WHITE,27)
  for j in range(len(pins)-2834):
   y=703-145*pins[2833+j];x=110+j*164/15
   line(x,y,x+164/15,y,MINT,6);line(x+164/15,y,x+164/15,703-145*pins[2834+j],MINT,5)
  if step:label(110,873,'0x07     /     DECODED FROM THE PIN',MINT,34)
 elif i in (26,27,49):
  r=runs[{26:0,27:1,49:4}[i]]
  title(105,340,{26:'One core',27:'Two cores',49:'Link down'}[i],111,'s')
  label(113,429,('16 CORES   /   ' if i==49 else '')+'18,001 OFFERED',WHITE,32)
  title(101,614,format(r['completed'],','),152,'b',MINT if i!=49 else RUST)
  title(107,691,'completed requests',47,'i')
  label(112,838,f"{r['failed']:,} "+('lost' if i==49 else 'rejected')+f"   /   {r['pending']} pending",WHITE,32)
  label(112,896,'p99   '+(f"{r['p99_ns']:,} ns" if i!=49 else 'undefined')+'    ·    completions only',SILVER,28)
 elif i==60:
  title(100,289,'Your turn.',130,'i')
  label(112,399,'python -m demo build/hil-soc',MINT,40)
  title(112,477,'Open the local report and inject your own fault.',39,'r')
  for n,t in enumerate(['RTL    /   PicoRV32 + PicoSoC, YosysHQ  ·  ISC','DIE    /   DEC Alpha 21066, Martijn Boer  ·  public domain','RACK   /   Frontier, Oak Ridge National Laboratory  ·  CC BY 2.0','AUDIO  /   Kokoro synthetic voices + original score','IMAGES /   Cropped and graded. Full credits in demo/film.']):label(112,644+53*n,t,SILVER,26)
 else:
  title(103,390,h,107,'s',WHITE,1460)
  rows={
   42:['01   COMPILE     C  ->  RV32I','02   BOOT        SRAM  /  PC 0x0000','03   READ        0x03000000  /  31 waits'],
   43:['CLOCK 101     STORE  /  0x00000800','EXPECTED      0xABCDEF07','OBSERVED      0xABCDEE07   ·   HALT'],
   44:['01    Write 32 words in order','02    Read 32 words in reverse','03    Transmit the low byte  /  0x07'],
   46:['16 patterns    ×    4 wait states','64 clean trials matched','1 injected fault rejected'],
   47:['17 domains    ×    3 phases','51 synthetic scenarios','Change one counter. Watch the verdict.'],
   48:['18,001 requests    /    fixed demand','1, 2, 4 and 16 cores','Final run    /    request link down'],
   50:['What was expected?','What came back?','What would expose a wrong answer?'],
   51:['PC  0x14     STORE    [0]  <-  10','PC  0x18     LOAD      x3  <-  10','PC  0x1C     EBREAK   /   16 retired']}[i]
  for j,row in enumerate(rows):
   if j<=step: title(112,555+103*j,row,44 if i in [42,43,51] else 51,'m' if i in [42,43,51] else 'r',WHITE if j<2 else RUST if i==43 else MINT,1280)
 return page
@lru_cache(44)
def source(path):
 im=cv.imread(path);h,w=im.shape[:2];rw=min(w,int(h*16/9));rh=min(h,int(w*9/16));x=(w-rw)//2;y=(h-rh)//2
 return cv.cvtColor(cv.resize(im[y:y+rh,x:x+rw],(W,H),interpolation=cv.INTER_AREA),cv.COLOR_BGR2RGB).tobytes()
old=None;txt=None
def frame(i,f):
 global old,txt
 u=f/lens[i]; photo=bg(i,u); t=(u*3)%1 if i in domains else u
 if i%2==0:t=1-t
 j=min(9,int(t*10))
 if photo.isnumeric():j=0
 if old!=(photo,j):
  old=photo,j
  if photo.isnumeric():
   a.write(source(photo+'.jpg'));b.write(source(photo+'.jpg'));flow.write(bytes(960*540*4))
  else:
   a.write(source(f'{photo}{j}.jpg'));b.write(source(f'{photo}{j+1}.jpg'));flow.write(np.load(f'{photo}{j}.npy').tobytes())
 step=int(u*6) if i in domains else int(u>.38) if i in (40,41,45) else int(u>.3)+int(u>.59)
 if txt!=(i,step):
  txt=i,step;ink.write(overlay(i,step,photo).tobytes())
 vals={'phase':t*10-j if not photo.isnumeric() else 0,'t':t,'fade':min(1,(f+1)/8,(lens[i]-f)/7),'contrast':.05 if i in domains else .26,'progress':(starts[i]+f)/total,'bar':{26:9989/18001,27:17999/18001,49:0}.get(i,-2 if i in [41,45,60] else -1),'swipe':min(1,u*2.6),'offset':.013*max(0,1-f/20)**2}
 for k,val in vals.items():P[k].value=val
 V.render(vertices=3);return target.read(components=3,alignment=1)
if __name__=='__main__':
 if len(sys.argv)==1:
  for i in order:
   img=Image.frombytes('RGB',(W,H),frame(i,int(lens[i]*.78)));img.resize((480,270)).save(f'frame{i}.jpg',quality=94)
   if i==40:img.save('opening.jpg',quality=94)
 else:
  out=sp.Popen(['ffmpeg','-loglevel','error','-y','-f','rawvideo','-pixel_format','rgb24','-video_size','1920x1080','-framerate','24','-i','-','-i','mix.wav','-i','meta.txt','-i','one-bit.vtt','-map','0:v','-map','1:a','-map','3:s','-map_metadata','2','-map_chapters','2','-c:s','mov_text','-metadata:s:s:0','language=eng','-c:v','h264_nvenc','-preset','p6','-tune','hq','-rc','vbr','-b:v','1620k','-maxrate','2800k','-bufsize','3800k','-multipass','fullres','-spatial-aq','1','-aq-strength','7','-g','72','-pix_fmt','yuv420p','-c:a','aac','-b:a','112k','-movflags','+faststart','movie.mp4'],stdin=sp.PIPE)
  for i in order:
   print(i,flush=True)
   for f in range(lens[i]):out.stdin.write(frame(i,f))
  out.stdin.close();sys.exit(out.wait())
