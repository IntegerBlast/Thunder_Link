"""Simulation PC :  pip install ziglang ; python run_tests.py"""
import os
import shutil
import subprocess
import sys
import tempfile

here = os.path.dirname(os.path.abspath(__file__))
src = os.path.join(os.path.dirname(here), "src")
TESTS = {"test_player.cpp": ["player/Smf.cpp", "player/PlayerCore.cpp"],
         "test_web.cpp": ["net/WebBridge.cpp"],
         "test_midi.cpp": ["engine/Output.cpp", "engine/Engine.cpp", "engine/Synth.cpp", "safety/Safety.cpp", "engine/Qcw.cpp"],
         "test_settings.cpp": ["engine/Output.cpp", "safety/Safety.cpp", "engine/Qcw.cpp", "config/Store.cpp", "config/Settings.cpp", "engine/Synth.cpp"],
         "test_core.cpp": ["engine/Output.cpp", "safety/Safety.cpp", "engine/Qcw.cpp"],
         "test_ui.cpp": ["engine/Output.cpp", "engine/Engine.cpp", "engine/Synth.cpp", "safety/Safety.cpp", "engine/Qcw.cpp", "ui/Screen.cpp", "ui/UI.cpp", "net/WebBridge.cpp", "config/Store.cpp", "config/Settings.cpp"],
         "test_boot.cpp": ["engine/Output.cpp", "engine/Engine.cpp", "engine/Synth.cpp", "safety/Safety.cpp", "engine/Qcw.cpp", "ui/Screen.cpp", "ui/UI.cpp", "net/WebBridge.cpp", "config/Store.cpp", "config/Settings.cpp"]}
HEADERS = ["esp_attr.h", "esp_timer.h", "esp_partition.h", "esp_rom_crc.h", "freertos/FreeRTOS.h"]
for cc in (["g++"], ["clang++"], [sys.executable, "-m", "ziglang", "c++"]):
    if len(cc) > 1 or shutil.which(cc[0]):
        break
bad = 0
with tempfile.TemporaryDirectory() as tmp:
    for h in HEADERS:
        os.makedirs(os.path.dirname(os.path.join(tmp, h)), exist_ok=True)
        with open(os.path.join(tmp, h), "w") as f:
            f.write('#pragma once\n#include "host.h"\n')
    for test, sources in TESTS.items():
        if len(sys.argv) > 1 and sys.argv[1] not in test:
            continue
        exe = os.path.join(tmp, test + ".exe")
        cmd = cc + ["-std=c++20", "-O1", "-Wall", "-Wno-missing-braces", "-I", tmp, "-I", os.path.join(here, "stubs"),
                    os.path.join(here, test)] + [os.path.join(src, s) for s in sources] + ["-o", exe]
        bad |= subprocess.call(cmd) or subprocess.call([exe])
sys.exit(bad)
