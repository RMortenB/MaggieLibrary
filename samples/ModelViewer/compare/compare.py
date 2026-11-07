# Side-by-side V2 (left) and OpenGL (right) for each 36-degree step, plus per-angle coverage numbers. Writes compare_NNN.png and compare_all.png.
import numpy as np, struct, zlib
W,H=640,360
BG=np.array((0x11,0x22,0x33))
def png(fn,im):
    raw=b''.join(b'\0'+im[y].tobytes() for y in range(im.shape[0]))
    ch=lambda t,x: struct.pack('>I',len(x))+t+x+struct.pack('>I',zlib.crc32(t+x)&0xffffffff)
    open(fn,'wb').write(b'\x89PNG\r\n\x1a\n'+ch(b'IHDR',struct.pack('>IIBBBBB',im.shape[1],im.shape[0],8,2,0,0,0))+ch(b'IDAT',zlib.compress(raw))+ch(b'IEND',b''))
rows=[]
print('angle  V2 px  GL px  only-V2  only-GL  mean |colour diff| where both')
for k in range(10):
    raw=np.frombuffer(open(f'cap{k:02d}.raw','rb').read(),dtype='>u2').reshape(H,W).astype(int)
    v2=np.stack([((raw>>11)&31)*255//31,((raw>>5)&63)*255//63,(raw&31)*255//31],-1).astype(np.uint8)
    d=open(f'glcap{k:02d}.ppm','rb').read(); gl=np.frombuffer(d.split(b'\n',3)[3],np.uint8).reshape(H,W,3)
    mv=raw!=0x1106
    q=(gl.astype(int)>>3<<3); mg=(np.abs(gl.astype(int)-BG).sum(-1)>12)
    both=mv&mg
    err=np.abs(v2[both].astype(int)-gl[both].astype(int)).mean()
    print(f'{36*k:4d}  {mv.sum():6d} {mg.sum():6d} {int((mv&~mg).sum()):7d} {int((mg&~mv).sum()):7d}   {err:5.1f}')
    pair=np.concatenate([v2,np.full((H,4,3),255,np.uint8),gl],1)
    png(f'compare_{36*k:03d}.png',pair)
    rows.append(pair)
# contact sheet: crop each pair to the model's band and stack
sheet=np.concatenate([r[40:320] for r in rows],0)
png('compare_all.png',sheet[::2,::2])
