"""Run only against the test instance created by online/check.c on a connected CT07."""
import subprocess as sp,socket,struct,sys
from cryptography.hazmat.primitives.ciphers import Cipher,modes
from cryptography.hazmat.decrepit.ciphers.algorithms import TripleDES
wifi=len(sys.argv)==2
host=sys.argv[1] if wifi else '127.0.0.1'
port=5900 if wifi else sp.check_output(['adb','forward','tcp:0','tcp:5900'],text=True).strip()
try:
    p=sp.Popen(['adb','shell','ulimit -c 0; /run/online-check '+('wifi' if wifi else 'vnc')],stdout=sp.PIPE,text=True)
    for password in (b'First123',b'Test245',b''):
        ready=p.stdout.readline().strip()
        assert ready=='READY',ready
        with socket.create_connection((host,int(port)),3) as s:
            f=s.makefile('rb')
            assert f.read(12)==b'RFB 003.008\n'
            s.sendall(b'RFB 003.008\n')
            method=b'\x02' if password else b'\x01'
            assert f.read(2)==b'\x01'+method
            s.sendall(method)
            if password:
                key=bytes(int(format(n,'08b')[::-1],2) for n in password.ljust(8,b'\0'))
                s.sendall(Cipher(TripleDES(key*3),modes.ECB()).encryptor().update(f.read(16)))
            assert f.read(4)==bytes(4)
            s.sendall(b'\1')
            hdr=f.read(28)
            assert hdr[-4:]==b'CT07'
            s.sendall(struct.pack('>BBHHHH',3,0,0,0,240,320))
            assert len(f.read(16))==16
            data=f.read(240*320*2)
            assert len(data)==153600 and len(set(data))>15
            s.sendall(struct.pack('>BBHI',4,1,0,0xff52))
            s.sendall(struct.pack('>BxxxI',6,5)+b'hello')
            assert p.stdout.readline().strip()=='key OK'
            print('RFB OK',bool(password))
    assert 'VNC OK' in p.stdout.read()
    p.wait()
finally:
    if not wifi: sp.run(['adb','forward','--remove','tcp:'+port],check=True)
