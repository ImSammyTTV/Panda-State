"""lights.py <name> <app0 image> <app1 image or ->
One emulated start of a light-capture build (built with -DSIM_LIGHTS, see README.md here) with the given image in the
other slot. Leaves what the firmware asked of the LED drivers in <name>.lights, in the folder it is run from."""
import os, subprocess, sys
name, app0, app1 = sys.argv[1:4]
here = os.path.dirname(os.path.abspath(__file__)); flash = os.path.abspath(name + ".flash")
subprocess.check_call(["python3", os.path.join(here, "mkflash.py"), flash, app0, app1])
subprocess.check_call([os.path.join(here, "run.sh"), flash, "8"])
uart = open(flash + ".uart", "rb").read().decode("latin1").replace("\r", "")
lines = [l for l in uart.split("\n") if l.startswith("SIM ")]
open(name + ".lights", "w").write("\n".join(lines) + "\n")
print(name, len(lines), "lines,", "finished" if "SIM done" in lines else "DID NOT FINISH")
