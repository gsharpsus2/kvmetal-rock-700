#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>

// Knob look of the front panel: a black cap with a white pointer,
// and the scale printed around it (0-10 for the normal controls).
class PanelLookAndFeel : public juce::LookAndFeel_V4 {
public:
    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float startAngle, float endAngle,
                          juce::Slider&) override {
        const auto area = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                                 static_cast<float>(width), static_cast<float>(height));
        const auto centre = area.getCentre();
        const float r=juce::jmin(width,height)*.415f;
        const auto disk=juce::Rectangle<float>(2*r,2*r).withCentre(centre);
        g.setColour(juce::Colour(0x55000000));
        g.fillEllipse(disk.translated(1,3));
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff525252),disk.getX(),disk.getY(),
                          juce::Colour(0xff080808),disk.getRight(),disk.getBottom(),false));
        g.fillEllipse(disk);
        g.setColour(juce::Colour(0xff777777));
        g.drawEllipse(disk.reduced(1),.8f);
        g.drawEllipse(disk.reduced(12),.9f);
        g.setColour(juce::Colours::white);
        g.setFont(juce::FontOptions(10.f,juce::Font::bold));
        const float sweep=endAngle-startAngle;
        for(int i=0;i<=10;++i) {
            juce::Graphics::ScopedSaveState save(g);
            g.addTransform(juce::AffineTransform::rotation((sliderPos-i*.1f)*sweep)
                           .translated(centre.x,centre.y));
            g.drawText(juce::String(i),juce::Rectangle<float>(-8,1-r,16,12),juce::Justification::centred);
        }
        g.setColour(juce::Colours::black);
        juce::Path mark;
        mark.addTriangle(centre.x-3,disk.getY()-6,centre.x+3,disk.getY()-6,centre.x,disk.getY()-1);
        g.fillPath(mark);
        g.addTransform(juce::AffineTransform::rotation((sliderPos-.5f)*sweep)
                       .translated(centre.x,centre.y));
        g.setColour(juce::Colour(0xff858585));
        g.fillRoundedRectangle(-7,12-r,14,2*r-24,3);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff474747),-6,0,juce::Colour(0xff121212),5,0,false));
        g.fillRoundedRectangle(-6,13-r,12,2*r-26,2);
    }
};
