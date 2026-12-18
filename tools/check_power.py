"""Run ngspice on the coupled 050377 bench. Standard Python, no extra packages."""
from pathlib import Path
import csv, math, shutil, subprocess, tempfile
from statistics import fmean

root = Path(__file__).resolve().parents[1]
out = root / "build" / "spice700"
out.mkdir(parents=True,exist_ok=True)
exe = shutil.which("ngspice_con") or shutil.which("ngspice")
if not exe:
    raise SystemExit("ngspice required")
deck = (root / "tools/rock700_power.cir").read_text()
names = "t vp vn plus minus tp16 tp19 tp17 tp20 tp18 cp1 cp2 tp6 tp7 tp8 heat".split()
def run(rw, amp, leakage=0):
    with tempfile.TemporaryDirectory() as folder:
        path = Path(folder)
        case = deck.replace("rw=1.0",f"rw={rw}").replace("amp=1.5",f"amp={amp}")
        if leakage:
            # Damping for the otherwise ideal leakage branches.
            case=case.replace(".control","Rdamp1 a at 5k\nRdamp2 b bt 5k\n.control")
            case=case.replace("Rtop a ac1",f"Ltop a at {leakage}\nRtop at ac1")
            case=case.replace("Rbottom b ac2",f"Lbottom b bt {leakage}\nRbottom bt ac2")
        (path/"case.cir").write_text(case)
        subprocess.run([exe,"-b","-o","results.log","case.cir"],cwd=path,
                       stdout=subprocess.DEVNULL,check=True,timeout=90)
        log = (path/"results.log").read_text(errors="replace")
        if "aborted" in log.lower() or "Error:" in log:
            raise RuntimeError(log[-1200:])
        with (path/"trace.dat").open() as src:
            data = [list(map(float,line.split())) for line in src]
    assert len(data)==64001 and abs(data[-1][0]-.32)<1e-9
    assert all(len(row)==len(names) and all(map(math.isfinite,row)) for row in data)
    return dict(zip(names,zip(*data)))

def rms(x):
    return math.sqrt(fmean(v*v for v in x))
def evaluate(d,ms):
    # Two full mains periods, 40 full audio cycles
    w = {k:xs[200*ms:200*(ms+40)] for k,xs in d.items()}
    y = [a-b for a,b in zip(w["cp1"],w["cp2"])]
    def harmonic(k):
        a=2*math.pi*k/200
        return 2*math.hypot(fmean(v*math.cos(a*i) for i,v in enumerate(y)),
                            fmean(v*math.sin(a*i) for i,v in enumerate(y)))
    h1=harmonic(1)
    thd=100*math.sqrt(sum(harmonic(k)**2 for k in range(2,11)))/h1 if ms==170 else None
    p,n=w["vp"],w["vn"]
    return dict(vp=fmean(p),vn=fmean(n),rippleP=max(p)-min(p),rippleN=max(n)-min(n),
                preP=fmean(w["plus"]),preN=fmean(w["minus"]),heat=fmean(w["heat"]),
                tp6=fmean(w["tp6"]),tp7=fmean(w["tp7"]),tp8=rms(w["tp8"]),
                tp17dc=fmean(w["tp17"]),tp20dc=fmean(w["tp20"]),
                tp18=rms(w["tp18"]),tp21=rms(w["cp1"]),load=rms(y),
                watts=rms(y)**2/8,thd_pct=thd)
def plot(d):
    svg=['<svg xmlns="http://www.w3.org/2000/svg" width="1000" height="590" viewBox="0 0 1000 590">',
         '<rect width="100%" height="100%" fill="#101c2c"/>',
         '<g font-family="Segoe UI, sans-serif" fill="#e2ebf5" font-size="15">',
         '<text x="50" y="40" font-size="24">Rock 700 · ngspice · 50 Гц · 1 Ом на полуобмотку</text>',
         '<rect x="345" y="93" width="330" height="427" fill="#20374a"/>']
    for j,(field,title,low,high,color) in enumerate([
        ("vp","Положительная шина, В",30,42,"#54ddc6"),
        ("vn","Модуль отрицательной шины, В",30,42,"#fab66d"),
        ("heat","Напряжение накала, В",10,13,"#c4abff")]):
        top=93+150*j
        svg.append(f'<text x="70" y="{top-10}" fill="{color}">{title}</text>')
        for v in (low,(low+high)/2,high):
            y=top+110*(high-v)/(high-low)
            svg.append(f'<path stroke="#405264" d="M70 {y}h880"/><text x="25" y="{y+5}">{v:g}</text>')
        pts=" ".join(f"{70+i*880/64000:.2f},{top+110*(high-abs(d[field][i]))/(high-low):.2f}" for i in range(0,64001,20))
        svg.append(f'<polyline fill="none" stroke="{color}" stroke-width="2" points="{pts}"/>')
    for i in range(0,321,40):
        svg.append(f'<text x="{70+i*2.75}" y="531" text-anchor="middle">{i}</text>')
    svg.append('<text x="70" y="570">Время, мс · Затенённый участок — сигнал 1 кГц на TP15, амплитуда 1,5 В · Нагрузка 8 Ом</text></g></svg>')
    (out/"rails.svg").write_text("\n".join(svg),encoding="utf8")

if __name__=="__main__":
    rows=[]
    for label,r,a in [("service",1.,.2*math.sqrt(2)),("lowR",.5,1.5),("base",1.,1.5),("highR",1.5,1.5)]:
        d=run(r,a)
        for state,ms in [("idle",60),("burst",170),("recovery",280)]:
            row=dict(case=label,rw=r,peak=a,state=state,**evaluate(d,ms))
            rows.append(row)
            print(label,state,*(f"{k}={row[k]:.4f}" for k in ("vp","vn","watts","tp18","tp21","thd_pct") if row[k]!=None),flush=True)
        idle,burst,recovery=rows[-3:]
        assert abs(idle["vp"]-recovery["vp"])<.3 and abs(idle["vn"]-recovery["vn"])<.3
        assert burst["vp"]<idle["vp"] and burst["vn"]>idle["vn"]
        if label=="base":
            plot(d)
    with (out/"results.csv").open("w",newline="") as f:
        w=csv.DictWriter(f,fieldnames=list(rows[0]))
        w.writeheader()
        w.writerows(rows)
