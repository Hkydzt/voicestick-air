import serial, time, sys
port=sys.argv[1] if len(sys.argv)>1 else "COM24"
ser=serial.Serial()
ser.port=port; ser.baudrate=115200; ser.timeout=0.2
ser.dtr=False; ser.rts=False
ser.open()
def read(tag, secs=2.0):
    end=time.time()+secs; buf=bytearray()
    while time.time()<end:
        d=ser.read(4096)
        if d: buf.extend(d)
    print(f"== {tag}: {len(buf)} bytes ==")
    if buf: print(bytes(buf).decode("utf-8","replace"))
for dtr,rts in [(False,False),(True,False),(False,True),(True,True),(False,False)]:
    ser.dtr=dtr; ser.rts=rts
    time.sleep(0.15)
    read(f"dtr={dtr} rts={rts}",3)
ser.close()
