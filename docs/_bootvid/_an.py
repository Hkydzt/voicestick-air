import wave, struct, math
w=wave.open(r'D:\ESP_Project\voicestick_repo\docs\_bootvid\audio.wav','rb')
n=w.getnframes(); sr=w.getframerate(); sw=w.getsampwidth(); ch=w.getnchannels()
data=w.readframes(n); w.close()
import array
a=array.array('h'); a.frombytes(data)
# mono assumed ch==1
N=len(a); dur=N/sr
print('sr',sr,'ch',ch,'frames',N,'dur',round(dur,3))
win=int(sr*0.01)  # 10ms
rms=[]
for i in range(0,N-win,win):
    s=0
    for j in range(i,i+win):
        v=a[j]; s+=v*v
    rms.append(math.sqrt(s/win))
# threshold
thr=300
first=next((i for i,r in enumerate(rms) if r>thr), None)
last=next((i for i in range(len(rms)-1,-1,-1) if rms[i]>thr), None)
print('first_sound_s', None if first is None else round(first*0.01,2), 'last_sound_s', None if last is None else round(last*0.01,2))
# print envelope from 2.0s to end in 20ms steps
print('--- envelope 1.8s..end (20ms) ---')
step=2
for i in range(int(1.8*100), len(rms), step):
    t=round(i*0.01,2)
    bar='#'*min(60,int(rms[i]/300))
    print(f'{t:5.2f} {int(rms[i]):5d} {bar}')
