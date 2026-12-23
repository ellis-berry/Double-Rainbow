"""Save a screenshot of the Flipper screen (protobuf RPC screen stream).

    .venv/bin/python tools/flipper_screenshot.py out.png
"""
import serial, time, sys
from PIL import Image
out = sys.argv[1]
s = serial.Serial('/dev/ttyACM0', 230400, timeout=1, write_timeout=3)
time.sleep(0.3); s.read_all()
s.write(b'start_rpc_session\r'); time.sleep(0.5); s.read_all()
msg = bytes([0x08, 0x01, 0xA2, 0x01, 0x00])           # Main{command_id=1, gui_start_screen_stream_request{}}
s.write(bytes([len(msg)]) + msg)
buf = b''; t = time.time(); frame = None
while time.time() - t < 4 and frame is None:
    buf += s.read(4096)
    i = buf.find(b'\x0a\x80\x08')                        # ScreenFrame.data, 1024 bytes
    if i >= 0 and len(buf) >= i + 3 + 1024:
        frame = buf[i + 3:i + 3 + 1024]
stop = bytes([0x08, 0x02, 0x9A, 0x01, 0x00])           # Main{command_id=2, stop_session{}}
s.write(bytes([len(stop)]) + stop); time.sleep(0.5); s.read_all(); s.close()
if frame is None: sys.exit('no frame; got %d bytes: %r' % (len(buf), buf[:80]))
img = Image.new('1', (128, 64), 1)
for x in range(128):
    for y in range(64):
        if frame[x + (y // 8) * 128] >> (y % 8) & 1: img.putpixel((x, y), 0)
img.convert('RGB').resize((512, 256), Image.NEAREST).save(out)
print('saved', out)
