#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>

// Knob look of the front panel: a black cap with a white pointer,
// and the scale printed around it (0-10 for the normal controls).
class PanelLookAndFeel : public juce::LookAndFeel_V4 {
public:
    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float startAngle, float endAngle,
                          juce::Slider& slider) override {
        const auto area = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                                 static_cast<float>(width), static_cast<float>(height));
        const auto centre = area.getCentre();
        const float ringR = static_cast<float>(juce::jmin(width, height)) * 0.5f - 4.0f;
        const float knobR = ringR - 8.0f;

        // Scale numbers. Controls of range 0..10 get 0..10 printed around them;
        // the Output trim (dB) gets its two end values instead.
        g.setColour(juce::Colour::fromRGB(35, 32, 30));
        g.setFont(juce::FontOptions(8.0f, juce::Font::bold));
        auto printAt = [&](float angle, const juce::String& text) {
            const juce::Point<float> p(centre.x + ringR * std::sin(angle),
                                       centre.y - ringR * std::cos(angle));
            g.drawText(text, juce::Rectangle<float>(16.0f, 10.0f).withCentre(p),
                       juce::Justification::centred, false);
        };
        if (slider.getMinimum() == 0.0 && slider.getMaximum() == 10.0) {
            for (int n = 0; n <= 10; ++n)
                printAt(startAngle + (endAngle - startAngle) * (static_cast<float>(n) / 10.0f),
                        juce::String(n));
        } else {
            printAt(startAngle, juce::String(static_cast<int>(slider.getMinimum())));
            printAt(endAngle, "+" + juce::String(static_cast<int>(slider.getMaximum())));
        }

        // Metal bezel, then the black cap.
        const auto knobArea = juce::Rectangle<float>(knobR * 2.0f, knobR * 2.0f).withCentre(centre);
        g.setColour(juce::Colour::fromRGB(150, 150, 148));
        g.fillEllipse(knobArea.expanded(2.0f));

        juce::ColourGradient cap(juce::Colour::fromRGB(74, 74, 74),
                                 knobArea.getX() + knobR * 0.6f, knobArea.getY() + knobR * 0.4f,
                                 juce::Colour::fromRGB(6, 6, 6),
                                 knobArea.getRight(), knobArea.getBottom(), true);
        g.setGradientFill(cap);
        g.fillEllipse(knobArea);

        // White pointer.
        const float a = startAngle + (endAngle - startAngle) * sliderPos;
        g.setColour(juce::Colours::white);
        g.drawLine(centre.x + knobR * 0.25f * std::sin(a), centre.y - knobR * 0.25f * std::cos(a),
                   centre.x + knobR * 0.90f * std::sin(a), centre.y - knobR * 0.90f * std::cos(a),
                   2.2f);
    }
};
