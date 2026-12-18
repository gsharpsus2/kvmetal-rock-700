"""Independent schematic 050377 checks. Run from the project root with ngspice."""
import math, shutil, subprocess, tempfile
from pathlib import Path

exe = shutil.which("ngspice_con") or shutil.which("ngspice")
normal = Path("tools/tone.cir").read_text().split(".subckt tones")[1].split("\n",1)[1].split("R42 ")[0]
def run(deck, commands):
    with tempfile.TemporaryDirectory() as d:
        Path(d,"model.cir").write_text("Rock 700\n"+deck+"\n.control\nset wr_singlescale\n"+commands+"\nquit\n.endc\n.end\n")
        subprocess.run([exe,"-b","-o","model.log","model.cir"],stdout=subprocess.DEVNULL,cwd=d,check=True,timeout=30)
        return [list(map(float,l.split())) for l in Path(d,"out.dat").read_text().splitlines()]

def front(w):
    return run(normal+f"""
.param B=7500 M=300 T=7500 V=25000
V2 tp2 0 AC 0.0316
C4 tp2 in 22u
R22 in a 1k
R23 a b1 22k
R24 b1 f 22k
R25 f 0 8200
C12 a f 33n
C13 a 0 33n
C14 b1 0 33n
E2A tp3 0 f inv 1e7
C15 tp3 inv 470p
R27 inv lo 47k
R28lo lo tp3 {50000*w}
R28hi tp3 hi {50000*(1-w)}
R26 inv foot 3300
C16 foot 0 470n
C17 hi r 470n
R29 r gate 3300
RQ1 gate neg 45
E2B tp5 0 0 neg 1e7
R30 neg tp5 180k
C18 neg tp5 100p
""","ac lin 1 1000 1000\nwrdata out.dat vm(tp3) vm(tp5) vm(tp4)")

def tube(amp):
    return run(f"""
V5 tp5 0 sin(0 {amp} 1000)
R31 tp5 v 100k
Vp p 0 16
Vm m 0 -16
R35 p a 1500
R36 a 0 220
R37 b 0 220
R38 b m 1500
B1 v a I=0.00031*max(0,v(v,a)+0.53)^3
B2 b v I=0.00031*max(0,v(b,v)+0.53)^3
C20 v grid 47n
R39 grid 0 1meg
E3 tp8 0 grid fb 1e7
R40 tp8 fb 22k
C21 tp8 fb 1n
R41 fb 0 3600
""","tran 1u 20m 18m 1u\nlinearize v(tp8)\nwrdata out.dat v(tp8)")

if __name__=="__main__":
    x=.1
    for name,w in [('power30',x**(math.log(.30)/math.log(.5))),('exp30',(5.44**x-1)/4.44),('reverse70',1-(5.44**(1-x)-1)/4.44)]:
        _,a,b,c=front(w)[0]
        print(name,'TP3/5/4',a,b,c)
        if name=='power30':
            assert abs(a/.3-1)<.05 and abs(b/1.05-1)<.05
    for amp in (1,4,10):
        data=tube(amp)
        print('TP5 peak',amp,'TP8 RMS',math.sqrt(sum(min(13.5,abs(y))**2 for t,y in data[:-1])/(len(data)-1)))
