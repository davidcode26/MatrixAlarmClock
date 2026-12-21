#!/usr/bin/env python3
"""Record the clock's audio test and save it as a WAV file.

Close the serial monitor first (only one program can use the port), then:

    pip3 install pyserial            # once
    python3 tools/capture_audio.py /dev/cu.usbmodem101            # Christmas song
    python3 tools/capture_audio.py /dev/cu.usbmodem101 newyear    # another theme's song

It sends 'r' to the clock, which plays 42 seconds of test sound (silence, a
sweep, 30 s of the theme's song as it would play today, silence) while
recording what it plays and what both microphones hear. When it finishes,
this script saves capture-YYYYMMDD-HHMMSS.wav with three channels:
    1 = the sound sent to the speaker, 2 = left mic, 3 = right mic
Stay quiet until the song stops, then say "okay, I'm up" once.
Theme names: newyear valentine mardigras stpatrick easter fiesta cinco
mothersday memorial fathersday july4 school halloween muertos veterans
thanksgiving hanukkah christmas birthday.
"""
import base64
import struct
import sys
import time

try:
    import serial
except ImportError:
    sys.exit("needs pyserial:  pip3 install pyserial")

port = sys.argv[1] if len(sys.argv) > 1 else "/dev/cu.usbmodem101"
theme = sys.argv[2] if len(sys.argv) > 2 else ""
ser = serial.Serial(port, 115200, timeout=60)
time.sleep(0.5)
ser.reset_input_buffer()
ser.write(("r" + theme + "\n").encode())
print("recording... (follow the clock's instructions below)")

chunks, total, rate, chans = {}, None, 16000, 3
while True:
    line = ser.readline().decode("ascii", "replace").strip()
    if not line:
        sys.exit("timed out waiting for the clock")
    if line.startswith("AUDIOCAP BEGIN"):
        _, _, total, rate, chans = line.split()
        total, rate, chans = int(total), int(rate), int(chans)
        print(f"receiving {total // 1024} KB...")
    elif line.startswith("AUDIOCAP END"):
        break
    elif line.startswith("@") and total is not None:
        try:
            head, rest = line[1:].split(":", 1)
            data, check = rest.split("*")
            raw = base64.b64decode(data)
            if sum(raw) & 0xFFFFFFFF == int(check, 16):
                chunks[int(head)] = raw
        except ValueError:
            pass  # a line mixed with other log output; counted as missing below
    elif total is None:
        print(line)

data = bytearray()
missing = 0
for i in range((total + 383) // 384):
    part = chunks.get(i)
    if part is None:
        missing += 1
        part = bytes(min(384, total - i * 384))
    data += part
if missing:
    print(f"warning: {missing} lines were garbled and are silent in the file")

name = time.strftime("capture-%Y%m%d-%H%M%S.wav")
with open(name, "wb") as f:
    f.write(b"RIFF" + struct.pack("<I", 36 + len(data)) + b"WAVEfmt ")
    f.write(struct.pack("<IHHIIHH", 16, 1, chans, rate, rate * 2 * chans, 2 * chans, 16))
    f.write(b"data" + struct.pack("<I", len(data)) + data)
print(f"saved {name} - attach it in the chat")
