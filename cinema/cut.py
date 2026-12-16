from pathlib import Path

from cinema.playlist import FPS, ORDER as order, parse, timeline, captions, chapters_json, metadata
texts = parse()
plan = timeline()
lens, starts, total = (plan[k] for k in ("lens", "starts", "total"))
domains = [i for i in order if 7 <= i <= 24]

def stamp(fr,full=False):
 t=fr/FPS
 return (f'00:{int(t//60):02d}:{int(t%60):02d}.{round(t%1*1000):03d}' if full else f'{int(t//60):02d}:{int(t%60):02d}')
if __name__=='__main__':
 import numpy as np
 import scipy.io.wavfile as wav
 d=Path('.')
 rate=24000;N=total*1000
 music=np.zeros(N,'f');voice=np.zeros_like(music)
 for i in order:
  start=starts[i]
  v=texts[i][2]
  if not v:continue
  sr,a=wav.read(f'voice{i}.wav');assert sr==rate
  a=a.astype('f')/32768
  a=a*(.118/max(.001,np.sqrt(np.mean(a*a))))
  offset=start*1000+10500;voice[offset:offset+len(a)]=a
 def tone(sec,hz,dur,amp,attack=.03,decay=2):
  x=int(sec*rate);n=min(int(rate*dur),N-x)
  if n<1:return
  t=np.arange(n)/rate
  music[x:x+n]+=amp*np.sin(2*np.pi*hz*t)*(1-np.exp(-t/attack))*np.exp(-t*decay/dur)*np.minimum(1,(n/rate-t)*7)
 for j,t in enumerate(np.arange(2,total/FPS-6,3.2)):
  root=[36,32,39,34,36,43,41,34][j%8]
  freq=lambda k:440*2**((k-69)/12)
  for k in [root,root+7,root+14,root+24]:
   for detune in [.998,1.002]:tone(t,freq(k)*detune,6,.009,.7,2.7)
  for step in range(4):
   tone(t+step*.8,freq(root-5),.62,.036,.018,4)
   if step!=2:tone(t+step*.8+.4,freq([72,79,74,67,70,74][(j+step)%6]),1.6,.011,.007,6)
 for i in order:
  for u in ([0,.333,.667] if i in domains else [0]):
   t=(starts[i]+lens[i]*u)/FPS;tone(t,74,.55,.064,.006,5);tone(t,1370,.075,.021,.002,4)
 for j in range(10):tone(starts[45]/FPS+1+j*.7,880 if j in [1,2,3,9] else 440,.12,.018,.003,4)
 music[-rate*4:]*=np.linspace(1,0,rate*4)
 wav.write('mix.wav',rate,(np.tanh(voice*1.45+music)*30000).astype('int16'))
 (d/'one-bit.vtt').write_text(captions()); (d/'chapters.json').write_text(chapters_json())
 Path('meta.txt').write_text(metadata());print(total,stamp(total))
