"""Render a cube-view GIF and exercise the same C++ renderer used on the device."""

import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from PIL import Image


PROJECT = Path(__file__).resolve().parents[1]
SIDE, FRAME_COUNT, FRAME_MS = 128, 480, 80
DRIVER = r"""
#include "rocky_render.h"
#include "rocky_motion.h"
#include "rocky_mesh.h"
#include "boot_button.h"
#include <math.h>
static uint16_t direct[holo::side * holo::side], reflected[holo::side * holo::side];
static const rocky::Vertex* toes[3];
static bool grounded(uint32_t now) {
    holo::motion::Pose pose;
    holo::motion::evaluate(now,pose);
    int planted=0;
    for (unsigned i=0;i<3;++i) {
        if (!toes[i]) for (const auto& v:rocky::vertices)
            if (v.group==i+1 && (!toes[i] || v.y<toes[i]->y)) toes[i]=&v;
        const auto& v=*toes[i];
        holo::motion::Vec rest={float(v.x),float(v.y),float(v.z)};
        auto point=holo::motion::deform(pose,i+1,holo::motion::bind(i+1,rest),rest);
        auto foot=pose.body.apply(point);
        if (!isfinite(foot.y) || foot.y<rest.y-1.0f) return false;
        if (fabsf(foot.y-rest.y)<1.0f) ++planted;
    }
    return holo::motion::airborne() || planted>=2;
}
extern "C" int stress() {
    BootButton button;
    const unsigned start=0xfffffc00u;
    // Press bounce, short release, then hold through rollover. Only one event per press.
    for (unsigned t=0;t<3200;++t) {
        bool down=(t>=10 && t<14) || (t>=18 && t<135) || (t>=138 && t<142)
               || (t>=300 && t<2700) || (t>=2740 && t<2850);
        auto want=ButtonEvent::None;
        if (t==172 || t==2880) want=ButtonEvent::NextAction;
        if (t==1150) want=ButtonEvent::NextLight;
        if (button.update(down,start+t)!=want) return 5;
    }
    // Twelve five-minute runs; sample the actual renderer across board restarts.
    for (unsigned seed=1;seed<=12;++seed) {
        holo::motion::reset(seed*17123u);
        const char* history[4]={};
        const char* seen[16]={};
        unsigned count=0, event=0;
        for (unsigned ms=0;ms<300000;ms+=200) {
            if (!grounded(ms)) return 1;
            unsigned current=holo::motion::actionNumber();
            if (current!=event) {
                auto name=holo::motion::currentAction();
                for (auto old:history) if (old==name) return 2;
                history[(current-1)%4]=name;
                unsigned i=0;
                while (i<count && seen[i]!=name) ++i;
                if (i==count && count<sizeof(seen)/sizeof(seen[0])) seen[count++]=name;
                event=current;
            }
            if (ms%1000==0) {
                holo::render(direct,ms,false);
                for (int y=0;y<128;++y) for (int x=0;x<128;++x)
                    if ((x<3||x>=125||y<3||y>=125) && direct[128*y+x]) return 3;
            }
        }
        if (count!=sizeof(seen)/sizeof(seen[0])) return 4;
    }
    // Interrupt a jump in midair: the first manual frame must match the last
    // automatic frame, and the dance must settle onto its three fixed feet.
    holo::motion::reset(2067);
    unsigned clock=0;
    for (;clock<120000;clock+=40) {
        if (!grounded(clock)) return 6;
        if (holo::motion::airborne()) break;
    }
    if (clock==120000) return 7;
    holo::render(direct,clock,false);
    holo::motion::nextAction(clock);
    holo::render(reflected,clock,false);
    for (unsigned i=0;i<holo::side*holo::side;++i) if (direct[i]!=reflected[i]) return 8;
    const holo::motion::Vec tips[]={{608,8,97},{-436,17,-510},{-632,0,266},{-19,360,759},{791,1102,561}};
    holo::motion::Vec planted[3];
    float leftMin=10000,leftMax=-10000,rightMin=10000,rightMax=-10000;
    for (unsigned dt=40;dt<3950;dt+=40) {
        holo::motion::Pose pose;
        holo::motion::evaluate(clock+dt,pose);
        if (dt<240) continue;
        for (unsigned i=0;i<5;++i) {
            auto pos=pose.body.apply(pose.bones[2*(i+1)].apply(tips[i]));
            if (i<3) {
                if (dt==240) planted[i]=pos;
                auto delta=pos-planted[i];
                if (fabsf(pos.y-tips[i].y)>1 || holo::motion::dot(delta,delta)>1) return 9;
            } else if (i==3) {
                leftMin=fminf(leftMin,pos.x); leftMax=fmaxf(leftMax,pos.x);
            } else {
                rightMin=fminf(rightMin,pos.x); rightMax=fmaxf(rightMax,pos.x);
            }
        }
    }
    if (leftMax-leftMin<250 || rightMax-rightMin<250) return 10;
    return 0;
}
extern "C" uint16_t* frame(unsigned index) {
    if (index==0) {
        holo::motion::reset(42017);
        holo::motion::nextAction(0); // Open with the dance, then use the normal autonomous director.
    }
    uint32_t now=index*80;
    if (!grounded(now)) return nullptr;
    holo::render(direct,now,false);
    holo::render(reflected,now,true);
    for (int y = 0; y < holo::side; ++y)
        for (int x = 0; x < holo::side; ++x)
            if (direct[y*holo::side+x] != reflected[(y+1)*holo::side-1-x]) return nullptr;
    return direct;
}
"""
NATIVE_MAIN = r"""
#include <stdio.h>
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#endif
int main() {
#ifdef _WIN32
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    if (int result=stress()) { fprintf(stderr,"Motion stress check %d failed",result); return 1; }
    for (unsigned i=0; i<480; ++i) {
        const uint16_t* pixels = frame(i);
        if (!pixels || fwrite(pixels, sizeof(uint16_t), 128*128, stdout) != 128*128) return 1;
    }
}
"""
WASM_MAIN = r"""
const fs=require("fs");
(async () => {
    const {instance} = await WebAssembly.instantiate(fs.readFileSync(process.argv[1]),
        {env:{sinf:Math.sin, cosf:Math.cos, sqrtf:Math.sqrt,
              fmaxf:Math.max, fminf:Math.min, fmodf:(x,y)=>x%y}});
    const result=instance.exports.stress();
    if(result) throw new Error("Motion stress check "+result+" failed");
    for(let i=0; i<480; i++) {
        const p=instance.exports.frame(i);
        if(!p) throw new Error("Pose or reflection mismatch at frame "+i);
        fs.writeFileSync(1,Buffer.from(instance.exports.memory.buffer,p,128*128*2));
    }
})().catch(e=>{console.error(e);process.exitCode=1;});
"""


def render_frames(work, compiler, wasm_clang):
    driver = work / "host.cpp"
    sources = ["-std=c++11", "-O2", "-I", str(PROJECT / "HoloAvatar"),
               str(driver), str(PROJECT / "HoloAvatar/rocky_render.cpp"),
               str(PROJECT / "HoloAvatar/rocky_motion.cpp")]
    if wasm_clang:
        compiler = Path(wasm_clang).resolve()
        sysroot = compiler.parents[1] / "emscripten/cache/sysroot"
        wasm = work / "render.wasm"
        driver.write_text(DRIVER, encoding="ascii")
        subprocess.run([str(compiler), "--target=wasm32-unknown-unknown", "-nostdinc++", "--sysroot", str(sysroot),
                        *sources, "-nostdlib", "-mbulk-memory", "-Wl,--no-entry,--export=frame,--export=stress",
                        "-Wl,--export-memory,--allow-undefined", "-o", str(wasm)], check=True)
        command = ["node", "-e", WASM_MAIN, str(wasm)]
    else:
        path = compiler or os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++")
        if not path:
            sys.exit("Specify --cxx for a native C++ compiler or --wasm-clang for Unity WebGL Clang.")
        driver.write_text(DRIVER + NATIVE_MAIN, encoding="ascii")
        exe = work / ("render.exe" if os.name == "nt" else "render")
        subprocess.run([path, *sources, "-o", str(exe)], check=True)
        command = [str(exe)]
    return subprocess.check_output(command)


def create_preview(raw, destination):
    size = SIDE * SIDE * 2
    if len(raw) != size * FRAME_COUNT:
        raise ValueError("Unexpected preview frame count")
    frames, margins, widths, heights = [], [], [], []
    for index in range(FRAME_COUNT):
        block = raw[index * size : (index + 1) * size]
        # PIL's packed 16-bit decoder names the storage order, not the channel significance.
        image = Image.frombytes("RGB", (SIDE, SIDE), block, "raw", "BGR;16")
        box = image.getbbox()
        if not box:
            raise ValueError(f"Empty frame {index}")
        x0, y0, x1, y1 = box
        margin = min(x0, y0, SIDE-x1, SIDE-y1)
        if margin < 5 or max(x1-x0, y1-y0) < 52:
            raise ValueError(f"Frame {index} violates framing: {box}")
        margins.append(margin)
        widths.append(x1-x0)
        heights.append(y1-y0)
        frames.append(image)
    # A shared palette keeps warm and cool facets steady throughout the actions.
    atlas = Image.new("RGB", (SIDE * 20, SIDE * 24))
    for i, frame in enumerate(frames):
        atlas.paste(frame, ((i % 20) * SIDE, (i // 20) * SIDE))
    palette = atlas.quantize(colors=255, dither=Image.Dither.NONE)
    # Reserve an exact black entry even if median cut merges the darkest samples.
    colors = palette.getpalette()
    colors[765:768] = [0, 0, 0]
    palette.putpalette(colors)
    indexed = [frame.quantize(palette=palette, dither=Image.Dither.NONE)
               .resize((SIDE * 2, SIDE * 2), Image.Resampling.NEAREST) for frame in frames]
    indexed[0].save(destination, save_all=True, append_images=indexed[1:],
                    optimize=False, duration=FRAME_MS, loop=0, disposal=1)
    print(f"{len(frames)} frames, 38.4s sample; button events, all 16 actions, cooldowns, foot contact and margins checked over 60 simulated minutes; "
          f"min margin={min(margins)}px, width={min(widths)}..{max(widths)}px, "
          f"height={min(heights)}..{max(heights)}px")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    compiler = parser.add_mutually_exclusive_group()
    compiler.add_argument("--cxx", help="native GCC/Clang C++ driver")
    compiler.add_argument("--wasm-clang", help="path to Unity WebGL's llvm/clang++.exe (requires Node)")
    parser.add_argument("--out", type=Path, default=PROJECT / "preview.gif")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as directory:
        raw_frames = render_frames(Path(directory), args.cxx, args.wasm_clang)
        create_preview(raw_frames, args.out)
