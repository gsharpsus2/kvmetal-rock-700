#pragma once
#include "Cabinet.h"
#include <cmath>
#include <vector>

namespace rock700 {
// Owner manual p.10, service manual p.3. All lengths in metres.
// The opening spans the inner width. Its fraction refers to external height.
struct Enclosure {
    double wall=.009, opening=.45;
    static constexpr double width=.520, height=.419, depth=.247, c=343.;

    // Approximate axial returns and inverted radiation around the rear edges.
    // Gains and damping are listening estimates, not measured plywood data.
    std::vector<float> impulse(double fs, bool withSpeaker=true) const {
        const double w=width-2*wall, h=height-2*wall, d=depth-2*wall;
        const double slot=opening*height, fraction=slot/h;
        const int count=static_cast<int>(std::ceil(.080*fs));
        std::vector<double> paths(count);
        auto tap=[&](double metres,double gain) {
            const double pos=metres*fs/c;
            const int n=static_cast<int>(pos);
            if (n+1>=count) return;
            paths[n]+=gain*(1-(pos-n));
            paths[n+1]+=gain*(pos-n);
        };
        // Centred driver, virtual receiver 25 cm in front, on axis.
        // Two horizontal and two vertical routes, relative to direct arrival.
        constexpr double front=.25;
        const double side=std::hypot(d,w/2)+depth+std::hypot(width/2,front)-front;
        const double end=std::hypot(d,slot/2)+(height-slot)/2+depth
                         +std::hypot(height/2,front)-front;
        tap(side,-.42*fraction);
        tap(end,-.42*fraction);
        // A few round trips along each axis. Loss includes escape via slot.
        for (double axis : {w,h,d}) {
            const double closed=1-fraction;
            double gain=.055*(axis==d ? closed : 1.);
            for (int k=1;k<=10;++k) {
                tap(2*k*axis,gain);
                gain*=.80*closed;
            }
        }
        // Smooth the indirect paths only. Direct sound through the grille
        // remains unfiltered. The speaker fit omits the generic box EQ.
        const double pole=std::exp(-c/(fs*std::sqrt(w*slot)));
        Cabinet speaker;
        speaker.prepare(fs);
        double tail=0;
        std::vector<float> ir(count);
        for (int i=0;i<count;++i) {
            tail=pole*tail+(1-pole)*paths[i];
            const double x=(i==0 ? 1. : 0.)+tail;
            ir[i]=static_cast<float>(withSpeaker ? speaker.processSpeaker(x) : x);
        }
        return ir;
    }
};
} // namespace rock700
