#!/usr/bin/env python3
"""Run with two paths: patched Mesa tree and uncharted-android checkout at f686316a.
Synthetic recorder drain only. No GPU, device timing, or full game thread.
"""
import sys, tempfile, subprocess
from pathlib import Path
mesa, app = (Path(x).resolve() for x in sys.argv[1:])
base=Path(__file__).resolve().parent
sys.argv=['test',str(mesa)]
exec((base/'test_er16_tiles.py').read_text().split('with tempfile.TemporaryDirectory()')[0])
with tempfile.TemporaryDirectory() as d:
    cpp=Path(d)/'joint.cpp'
    cpp.write_text(src.split('int main(')[0]+(base/'paired.cpp').read_text())
    subprocess.run(['c++','-O3','-std=c++20','-I'+str(base),'-I'+str(app/'gpu/shadps4/video_core/renderer_vulkan'),'-pthread',str(cpp),'-o',d+'/joint'],check=True)
    subprocess.run([d+'/joint'],check=True)
