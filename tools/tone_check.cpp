// Build with cl /std:c++17 /O2 /EHsc /I src tools/tone_check.cpp
#include "dsp/ToneStack.h"
#include <cstdio>
#include <cmath>
int main() {
    const double fs=192000, k=2*fs*470e3*68e-12;
    for (int i=0;i<9;++i) {
        int b=i==1?0:i==2?10:5, m=i==3?0:i==4?10:5, t=i==5?0:i==6?10:5, v=i==7?2:i==8?8:5;
        for (int f : {100,500,1000,3000,5000,8000}) {
            rock700::NormalTone tone;
            rock700::NormalVolume vol;
            rock700::DriveTone drive;
            tone.prepare(fs); vol.prepare(fs); drive.prepare(fs);
            tone.setControls(b,m,t); vol.setVolume(v); drive.setControls(b,m,t,v);
            double cn=0,cd=0;
            for (int n=0;n<38400;++n) {
                double x=.001*std::sin(6.283185307179586*f*n/fs), tp4;
                double a=vol.process(tone.process(x),tp4)*470/182;
                double d=drive.processEq(drive.processBody(x));
                if (n>=19200) { cn+=a*a; cd+=d*d; }
            }
            const double pole=1/std::hypot(1.,k*std::tan(3.141592653589793*f/fs));
            std::printf("%d %d %.10g %.10g\n",i,f,1000*pole*std::sqrt(cn/9600),1000*pole*std::sqrt(cd/9600));
        }
    }
}
