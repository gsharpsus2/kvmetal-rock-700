#pragma once

namespace rock700 {

// Sample-counted linear ramp. Repeated host blocks with the same target
// must not restart a transition. Zero samples initializes without a fade.
class Ramp {
public:
    void set(double target, int samples) noexcept {
        if (samples>0 && target==target_) return;
        target_=target;
        remaining_=samples;
        if (samples>0) step_=(target_-value_)/samples;
        else value_=target_;
    }
    void finish() noexcept { value_=target_; remaining_=0; }
    double next() noexcept {
        if (remaining_>0) {
            if (--remaining_==0) value_=target_;
            else value_+=step_;
        }
        return value_;
    }
    double value() const noexcept { return value_; }
private:
    double value_=0, target_=0, step_=0;
    int remaining_=0;
};

} // namespace rock700
