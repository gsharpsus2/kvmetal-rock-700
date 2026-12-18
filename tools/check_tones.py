"""From the project root, run python tools/check_tones.py after building build/tone_check.exe."""
import math, os, shutil, subprocess
from pathlib import Path

exe = shutil.which("ngspice_con") or shutil.which("ngspice") or str(
    Path(os.environ["LOCALAPPDATA"])/"Programs/ngspice-47/bin/ngspice_con.exe")
deck = Path("tools/tone.cir").read_text()
outputs = []
for i in range(9):
    b, m, t, v = [5]*4
    if i:
        knobs = [5]*4
        knobs[(i-1)//2] = (0 if i%2 else 10) if i<7 else (2 if i==7 else 8)
        b,m,t,v = knobs
    def audio(x):
        return {0:0, 5:.15, 10:1}[x]
    deck += (f"X{i} in n{i} d{i} tones B={50000*audio(b)} M={2000*audio(m)} "
             f"T={50000*audio(t)} L={5000*t} D={5000*m} V={5000*v}\n")
    outputs += [f"vm(n{i})", f"vm(d{i})"]
deck += ".control\nset wr_singlescale\nac lin 80 100 8000\nwrdata tones.dat " + " ".join(outputs) + "\nquit\n.endc\n.end\n"
Path("build/tones.cir").write_text(deck)
Path("build/tones.dat").unlink(missing_ok=True)
subprocess.run([exe,"-b","-o","tones.log","tones.cir"],cwd="build",check=True,timeout=45)
ref = [list(map(float,l.split())) for l in Path("build/tones.dat").read_text().splitlines()]
data = subprocess.check_output([str(Path("build/tone_check.exe").resolve())],text=True)
for ch in (0,1):
    errs=[]
    for row in data.splitlines():
        i,f,n,d=row.split()
        expected=ref[int(f)//100-1][1+2*int(i)+ch]
        errs.append((20*math.log10(float((n,d)[ch])/expected),int(i),int(f)))
    # Drive includes fixed TP9/TP10 calibration. Report it separately.
    offset=errs[2][0] if ch else 0
    worst=max((abs(e-offset),i,f) for e,i,f in errs)
    print(("Normal","Drive")[ch],"offset dB",round(offset,4),"max shape error dB / setting / Hz",worst)
    assert len(errs)==54 and worst[0]<.15
