import math, wave, struct, os
SR=16000; DUR=2.60; CH=2
notes=[(783.99,0.00,0.16),(1046.50,0.90,0.15),(1318.51,1.80,0.14)]
def env(t,start,attack,decay):
    if t<start: return 0.0
    dt=t-start
    return min(1.0,dt/attack)*math.exp(-decay*dt)
tp=2*math.pi; frames=int(SR*DUR); buf=bytearray()
for i in range(frames):
    t=i/SR; s=0.0
    for f,st,amp in notes:
        e=env(t,st,0.020,1.5)
        if e<=0: continue
        s+=amp*e*math.sin(tp*f*t)
        s+=amp*0.12*e*math.sin(tp*f*2.0*t)
    fl=0.50; fs=DUR-fl
    if t>fs:
        fd=(DUR-t)/fl
        if fd<0: fd=0.0
        s*=fd
    s=max(-1.0,min(1.0,s))
    v=int(s*32767)
    buf+=struct.pack('<hh',v,v)
out=os.path.join(r'D:\ESP_Project\voicestick_repo','docs','boot_sound.wav')
with wave.open(out,'wb') as w:
    w.setnchannels(CH); w.setsampwidth(2); w.setframerate(SR); w.writeframes(bytes(buf))
print('WROTE',out,os.path.getsize(out))
