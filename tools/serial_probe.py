import serial, sys, time

port = sys.argv[1] if len(sys.argv) > 1 else "COM25"
seconds = float(sys.argv[2]) if len(sys.argv) > 2 else 6.0
reset = len(sys.argv) > 3 and sys.argv[3] == "reset"

ser = serial.Serial()
ser.port = port
ser.baudrate = 115200
ser.timeout = 0.25
ser.dtr = False
ser.rts = False
ser.open()
time.sleep(0.2)
ser.reset_input_buffer()
if reset:
    # ESP32-S3 USB Serial/JTAG: pulse DTR/RTS to reset into app
    ser.dtr = True
    ser.rts = False
    time.sleep(0.1)
    ser.dtr = False
    time.sleep(0.1)
    ser.reset_input_buffer()
end = time.time() + seconds
buf = bytearray()
while time.time() < end:
    data = ser.read(4096)
    if data:
        buf.extend(data)
ser.close()
sys.stdout.buffer.write(bytes(buf))
sys.stdout.buffer.write(b"\n---END---\n")
