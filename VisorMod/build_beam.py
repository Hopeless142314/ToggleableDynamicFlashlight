"""Generate the projector and its compressed ASI resource on Windows."""
from pathlib import Path
import numpy as np
from PIL import Image

def encode(v):
    # Fit opaque grey endpoints per 4x4 block, with interpolated BC1 shades.
    b = v.reshape(len(v)//4,4,len(v)//4,4).transpose(0,2,1,3).reshape(-1,16)
    low = np.floor(b.min(axis=1)*31/255).astype(np.int32)
    high = np.minimum(31, np.maximum(low+1, np.ceil(b.max(axis=1)*31/255).astype(np.int32)))
    def endpoint(i):
        return (i << 11) | (np.rint(i*63/31).astype(np.int32)<<5) | i
    def luma(i):
        g = (endpoint(i)>>5)&63
        return (((i<<3)|(i>>2))*2 + ((g<<2)|(g>>4)))/3
    lo, hi = luma(low), luma(high)
    idx = np.clip(np.rint(3*(b-lo[:,None])/(hi-lo)[:,None]),0,3).astype(np.uint8)
    bits = np.array([1,3,2,0],np.uint32)[idx] << np.arange(0,32,2,dtype=np.uint32)
    data = np.column_stack([endpoint(high) | (endpoint(low)<<16), bits.sum(axis=1,dtype=np.uint32)])
    return data.astype('<u4').tobytes()

# Broad, nearly flat central disk with a smooth penumbra and a weak outer halo.
axis = (np.arange(2048,dtype=np.float32)+.5)/1024-1
r = np.hypot(axis[:,None],axis[None,:])
def fade(r,inner,outer):
    x = np.clip((r-inner)/(outer-inner),0,1)
    return 1-x*x*(3-2*x)
# Neutral lens with a bright core, a distinct shoulder and a soft halo.
angle = np.arctan2(axis[:,None],axis[None,:])
lens = r*(1+.008*np.sin(7*angle)+.004*np.cos(11*angle))
v = 169*fade(lens,.32,.75) + 32*fade(r,.47,.98) + 17*fade(r,0,.33)
v += (3*np.cos(r*49)+2*np.sin(6*angle))*fade(r,.34,.68)*np.minimum(r*10,1)
blocks = bytearray()
for n in [2048,1024,512,256,128,64,32,16,8,4]:
    body = encode(v)
    assert len(body)==n*n//2
    rgb = np.asarray(Image.frombytes('RGBA',(n,n),body,'bcn',(1,'BC1')))
    assert rgb[:,:,3].min()==255
    error = np.abs(rgb[:,:,:3].mean(axis=2)-v)
    # Coarse mips have up to the entire intensity range in a single BC1 block.
    span = np.ptp(v.reshape(n//4,4,n//4,4),axis=(1,3))
    assert np.all(error.reshape(n//4,4,n//4,4).max(axis=(1,3)) <= span/6+5)
    print(n, round(error.mean(),2), round(error.max(),2))
    if n==2048:
        assert not rgb[0,:,:3].any() and not rgb[-1,:,:3].any()
        print('RGB center',rgb[n//2,n//2,:3], 'mean',rgb[:,:,:3].mean(axis=(0,1)))
    blocks.extend(body)
    v = v.reshape(n//2,2,n//2,2).mean(axis=(1,3))


# Store a lossless MSZIP stream in the ASI. Keep raw data for the WARP test.
import ctypes as c
cabinet = c.WinDLL("cabinet", use_last_error=True)
raw = bytes(blocks)
packed = c.create_string_buffer(len(raw))
size = c.c_size_t()
compressor = c.c_void_p()
if not cabinet.CreateCompressor(2, None, c.byref(compressor)):
    raise c.WinError(c.get_last_error())
try:
    if not cabinet.Compress(compressor, raw, c.c_size_t(len(raw)),
                            packed, c.c_size_t(len(packed)), c.byref(size)):
        raise c.WinError(c.get_last_error())
finally:
    cabinet.CloseCompressor(compressor)
Path(__file__).with_name('SoftBeam.bc1').write_bytes(raw)
Path(__file__).with_name('SoftBeam.mszip').write_bytes(packed.raw[:size.value])
