# Read-only STK500v1 flash dump for a Bluno (bootloader answers ~0.44s after reset)
import os,termios,tty,time,select,fcntl,struct,sys,hashlib
fd=os.open('/dev/ttyACM0',os.O_RDWR|os.O_NOCTTY|os.O_NONBLOCK)
tty.setraw(fd)
a=termios.tcgetattr(fd); a[4]=a[5]=termios.B115200; a[2]|=termios.CLOCAL|termios.CREAD
termios.tcsetattr(fd,termios.TCSANOW,a)
def line(on): fcntl.ioctl(fd,termios.TIOCMBIS if on else termios.TIOCMBIC,struct.pack('I',termios.TIOCM_DTR|termios.TIOCM_RTS))
def rd(n,t):
    b=b'';e=time.time()+t
    while len(b)<n and time.time()<e:
        if select.select([fd],[],[],0.02)[0]: b+=os.read(fd,n-len(b))
    return b
def cmd(c,n,t=0.6):
    os.write(fd,c+b' '); r=rd(n+2,t)
    if len(r)!=n+2 or r[0]!=0x14 or r[-1]!=0x10: raise IOError(f'cmd {c.hex()} got {len(r)} bytes {r[:12].hex()}')
    return r[1:-1]
def connect():
    for d in (0.40,0.45,0.35,0.5,0.3,0.6,0.7,0.42):
        line(False); time.sleep(0.1); termios.tcflush(fd,termios.TCIOFLUSH); line(True); time.sleep(d)
        try: cmd(b'0',0,0.25); print('sync with delay',d); return True
        except IOError as e: print('delay',d,e); time.sleep(0.3)
def dump():
    if not connect(): raise IOError('no sync')
    print('signature',cmd(b'u',3).hex())
    out=b''
    for ad in range(0,32768,128):
        cmd(b'U'+struct.pack('<H',ad//2),0)
        out+=cmd(b't\x00\x80F',128)
    return out
res=[];end=time.time()+42
while len(res)<2 and time.time()<end:
    try: res.append(dump()); print('read',len(res[-1]),hashlib.sha256(res[-1]).hexdigest()[:16])
    except IOError as e: print('failed:',e)
os.close(fd)
if len(res)==2 and res[0]==res[1]:
    open('original_flash.bin','wb').write(res[0]); print('MATCH, saved')
else: sys.exit('no verified copy')
