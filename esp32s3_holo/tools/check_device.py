"""Sample live Rocky actions and save representative LCD frames (pyserial and Pillow)."""
import argparse
from collections import Counter
from pathlib import Path
import json
import re
import time

import serial
from PIL import Image, ImageOps, ImageDraw, ImageChops, ImageStat

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("port")
parser.add_argument("--out", type=Path, required=True)
args = parser.parse_args()
args.out.mkdir(parents=True, exist_ok=True)
with serial.Serial() as port:
    port.port, port.baudrate, port.timeout = args.port, 115200, .65
    port.rts, port.dtr = False, True
    port.open()

    def status():
        for _ in range(6):
            port.write(b"?")
            line = port.read_until(b"\n", 240).strip()
            if re.fullmatch(rb"ROCKY mode=rocky frames=\d+ render_us=\d+ pixels=\d+ light=\d+ "
                            rb"mirror=[01] rotation=[0-3] action=[a-z]+ event=\d+ air=[01]", line):
                return dict(field.split("=") for field in line.decode("ascii").split()[1:])
            time.sleep(.1)
            port.reset_input_buffer()
        raise RuntimeError("No Rocky status on the requested port")

    time.sleep(.35)
    port.write(b"a")
    time.sleep(.12)
    port.reset_input_buffer()
    first = status()
    start = time.monotonic()
    time.sleep(3)
    state = status()
    fps = (int(state["frames"])-int(first["frames"])) / (time.monotonic()-start)
    assert fps >= 20, fps

    # USB n/l dispatch the same actions as the BOOT button. A previous test
    # may have left the manual cursor anywhere in the fixed sequence.
    def command(key):
        port.write(key)
        time.sleep(.10)
        return status()

    sequence = ("hula","fistbump","jazzhands","knock","inspect","listen","brush","brace",
                "tap","bow","recoil","wave","sidestep","pivot","hop","rebound")
    for _ in sequence:
        if command(b"n")["action"]=="hula":
            break
    else:
        raise RuntimeError("Manual sequence did not reach hula")
    for expected in (*sequence[1:], "hula"):
        state = command(b"n")
        assert state["action"]==expected, (expected,state)
    dance_event = int(state["event"])
    initial_light = int(state["light"])
    levels = []
    for _ in range(4):
        state = command(b"l")
        levels.append(int(state["light"]))
        assert int(state["event"])==dance_event, state
    cycle = [32,62,102,160]
    start_level = cycle.index(initial_light)
    assert levels==[cycle[(start_level+i+1)%4] for i in range(4)], levels

    events, best, scores = {}, {}, {}
    onsets, counts = {}, Counter()
    jumps, missed = set(), 0
    dance_frames, dance_times = [], []
    start = time.monotonic()
    while time.monotonic()-start < 160:
        state = status()
        event, action = int(state["event"]), state["action"]
        events[event] = action
        port.write(b"f")
        header = port.read_until(b"\n", 64)
        raw = port.read(32768) if header.strip()==b"RGB565LE 128 128" else b""
        if len(raw)!=32768:
            missed += 1
            time.sleep(.15)
            port.reset_input_buffer()
            continue
        image = Image.frombytes("RGB", (128,128), raw, "raw", "BGR;16")
        if state["mirror"]=="1":
            image = ImageOps.mirror(image)
        box = image.getbbox()
        assert box and min(box[0],box[1],128-box[2],128-box[3]) >= 3, box
        if state["air"]=="1":
            jumps.add(event)
        counts[action] += 1
        if event==dance_event:
            dance_frames.append(image.resize((256,256),Image.Resampling.NEAREST))
            dance_times.append(time.monotonic())
        onset = onsets.setdefault(event,image)
        score = sum(ImageStat.Stat(ImageChops.difference(image,onset)).sum)
        if score >= scores.get(action,0):
            best[action], scores[action] = image, score
        if len(best)==len(sequence) and jumps and time.monotonic()-start>=65:
            break
        time.sleep(.06 if event==dance_event else .16)
    ordered = sorted(events.items())
    for i,(event,action) in enumerate(ordered):
        assert action not in [name for number,name in ordered[:i] if event-number<=4], ordered
    assert len(best)==len(sequence) and jumps and sum(counts.values())>=100, (counts,jumps)
    assert len(dance_frames)>=8, len(dance_frames)
    durations = [max(20,round(100*(b-a))*10) for a,b in zip(dance_times,dance_times[1:])]
    dance_frames[0].save(args.out/"rocky-hula.gif",save_all=True,append_images=dance_frames[1:],
                         duration=durations+[durations[-1]],loop=0,disposal=1)
    actions = list(sequence)
    sheet = Image.new("RGB", (4*192, ((len(actions)+3)//4)*214))
    draw = ImageDraw.Draw(sheet)
    for i,action in enumerate(actions):
        x,y = (i%4)*192,(i//4)*214
        sheet.paste(best[action].resize((192,192),Image.Resampling.NEAREST),(x,y))
        draw.text((x+5,y+191),action,fill="white")
    sheet.save(args.out/"rocky-actions.png")
    report = {"fps":round(fps,2),"samples":sum(counts.values()),"incomplete_usb_transfers":missed,
              "actions_seen":actions,"event_order":[a for _,a in ordered],"airborne_events":len(jumps),
              "usb_manual_cycle":actions,"usb_brightness_cycle":levels,"hula_frames":len(dance_frames)}
    (args.out/"device.json").write_text(json.dumps(report,indent=2),encoding="utf-8")
    print(json.dumps(report), flush=True)
