import serial, sys, time

port = sys.argv[1] if len(sys.argv) > 1 else "COM24"
seconds = float(sys.argv[2]) if len(sys.argv) > 2 else 8.0
ser = serial.Serial(port, 115200, timeout=0.25)
try:
    ser.rts = False
    ser.dtr = False
    time.sleep(0.1)
    ser.dtr = True
    ser.rts = False
    time.sleep(0.1)
    ser.rts = True
    ser.dtr = False
    time.sleep(0.1)
    ser.dtr = False
    ser.rts = False
    time.sleep(0.3)
    ser.reset_input_buffer()
    end = time.time() + seconds
    buf = bytearray()
    while time.time() < end:
        data = ser.read(4096)
        if data:
            buf.extend(data)
finally:
    ser.close()
sys.stdout.buffer.write(bytes(buf))
sys.stdout.buffer.write(b"\n---END---\n")
