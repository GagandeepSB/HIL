from cinema.scene import B, Vector, s, atom, gate, chip, macro, board, rack, wafer, server
import os
import sys
name=sys.argv[1];dict(atom=atom, gate=gate, chip=chip, macro=macro, board=board, rack=rack, wafer=wafer, server=server)[name]()
cam=s.camera;pos=cam.location.copy();target=pos+cam.rotation_euler.to_matrix()@Vector((0,0,-cam.data.dof.focus_distance))
s.cycles.samples=5;s.render.resolution_percentage=84
s.cycles.denoiser="OPTIX"
s.render.image_settings.file_format='JPEG';s.render.image_settings.quality=93
for i in range(11):
 t=i/10-.5
 cam.location=target+(pos-target)*(1-t*.135)+Vector((t*.8,t*.34,-t*.35))
 cam.rotation_euler=(target-cam.location).to_track_quat('-Z','Y').to_euler()
 cam.data.dof.focus_distance=(target-cam.location).length
 s.render.filepath=os.path.abspath(f'{name}{i}.jpg')
 B.ops.render.render(write_still=True)
