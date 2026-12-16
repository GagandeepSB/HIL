import cv2 as c,numpy as np
c.setNumThreads(3)
for name in 'chip server board gate macro rack wafer'.split():
 last=None
 for i in range(11):
  f=c.resize(c.imread(f'{name}{i}.jpg',0),(960,540))
  if last is not None:
   obj=c.DISOpticalFlow_create(c.DISOPTICAL_FLOW_PRESET_MEDIUM)
   flow=obj.calc(last,f,None)
   np.save(f'{name}{i-1}.npy',flow.astype('f2'))
  last=f
