#pragma once

#include "../DSP/AudioAnalysis.h"
#include "../DSP/SafetyLimiter.h"
#include "../Common/ThemePresets.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>

namespace vvst
{

// Real-time logarithmic FFT Spectrum Analyzer + Stereo Input/Output Peak Meters
class SpectrumComponent final : public juce::Component,
                                private juce::Timer
{
public:
    SpectrumComponent (AudioAnalysisEngine& analysisEngine, SafetyLimiter& limiterRef)
        : analysis (analysisEngine),
          limiter (limiterRef),
          theme (getThemePresetById ("studio_dark"))
    {
        startTimerHz (30);
    }

    ~SpectrumComponent() override
    {
        stopTimer();
    }

    void setTheme (const GuiThemePreset& newTheme)
    {
        theme = newTheme;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat().reduced (1.0f);
        const float r = theme.cornerRadius;

        g.setColour (theme.scopeBg);
        g.fillRoundedRectangle (bounds, r);

        // Reserve right 44px for stereo IN/OUT peak meters
        auto meterArea = bounds.reduced (6.0f, 18.0f).withBottom (bounds.getBottom() - 6.0f);
        auto metersRight = meterArea.removeFromRight (44.0f);
        auto plot = meterArea.withTrimmedRight (6.0f);

        // Frequency grid lines
        g.setColour (theme.scopeGrid.withAlpha (0.55f));
        static constexpr float tickNorms[5] = { 0.14f, 0.34f, 0.56f, 0.78f, 0.93f };
        static constexpr const char* tickLabels[5] = { "60", "250", "1k", "5k", "15k" };
        g.setFont (juce::Font (9.0f));
        for (int i = 0; i < 5; ++i)
        {
            const float x = plot.getX() + plot.getWidth() * tickNorms[i];
            g.setColour (theme.scopeGrid.withAlpha (0.55f));
            g.drawVerticalLine (static_cast<int> (x), plot.getY(), plot.getBottom());
            g.setColour (theme.textMuted.withAlpha (0.65f));
            g.drawText (tickLabels[i], static_cast<int> (x) - 14, static_cast<int> (plot.getBottom()) - 11,
                        28, 11, juce::Justification::centred);
        }

        // Spectrum curve + gradient fill
        if (! spectrumDb.empty())
        {
            juce::Path curve;
            const int n = static_cast<int> (spectrumDb.size());
            for (int i = 0; i < n; ++i)
            {
                const float x = plot.getX() + plot.getWidth() * (static_cast<float> (i) / static_cast<float> (n - 1));
                const float norm = juce::jlimit (0.0f, 1.0f, (spectrumDb[static_cast<size_t> (i)] + 90.0f) / 90.0f);
                const float y = plot.getBottom() - norm * plot.getHeight();
                if (i == 0) curve.startNewSubPath (x, y);
                else curve.lineTo (x, y);
            }

            juce::Path fill (curve);
            fill.lineTo (plot.getRight(), plot.getBottom());
            fill.lineTo (plot.getX(), plot.getBottom());
            fill.closeSubPath();

            juce::ColourGradient grad (theme.accentSecondary.withAlpha (0.45f), plot.getX(), plot.getY(),
                                       theme.accent.withAlpha (0.05f), plot.getX(), plot.getBottom(), false);
            g.setGradientFill (grad);
            g.fillPath (fill);

            g.setColour (theme.accentSecondary.interpolatedWith (theme.accent, 0.45f));
            g.strokePath (curve, juce::PathStrokeType (1.5f));
        }

        // Draw Stereo Input & Output Meters
        auto drawBar = [&] (juce::Rectangle<float> barRect, float peakLin)
        {
            g.setColour (theme.knobTrack);
            g.fillRoundedRectangle (barRect, 2.0f);

            const float db = (peakLin > 1e-5f) ? (20.0f * std::log10 (peakLin)) : -60.0f;
            const float norm = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
            const float h = barRect.getHeight() * norm;
            auto fillRect = barRect.withTop (barRect.getBottom() - h);

            auto col = theme.meterOk;
            if (db > -1.0f) col = theme.meterClip;
            else if (db > -6.0f) col = theme.meterWarn;
            g.setColour (col);
            g.fillRoundedRectangle (fillRect, 2.0f);
        };

        const float barW = 7.0f;
        const float gap = 2.0f;
        const float x0 = metersRight.getX() + 2.0f;
        drawBar ({ x0, metersRight.getY(), barW, metersRight.getHeight() }, limiter.getInputPeakL());
        drawBar ({ x0 + barW + gap, metersRight.getY(), barW, metersRight.getHeight() }, limiter.getInputPeakR());

        const float xOut = x0 + 2.0f * (barW + gap) + 5.0f;
        drawBar ({ xOut, metersRight.getY(), barW, metersRight.getHeight() }, limiter.getOutputPeakL());
        drawBar ({ xOut + barW + gap, metersRight.getY(), barW, metersRight.getHeight() }, limiter.getOutputPeakR());

        // Top HUD labels
        const auto hud = bounds.reduced (8.0f, 3.0f).withHeight (14.0f);
        g.setFont (juce::Font (juce::Font::getDefaultMonospacedFontName(), 10.0f, juce::Font::bold));
        g.setColour (theme.textMuted);
        g.drawText ("SPECTRUM FFT", hud.toNearestInt(), juce::Justification::centredLeft, false);

        g.setColour (safetyFlashFrames > 0 ? theme.meterClip : theme.textMuted);
        g.drawText (safetyFlashFrames > 0 ? "LIMIT!" : "IN  OUT", hud.toNearestInt(), juce::Justification::centredRight, false);

        g.setColour (theme.panelBorder);
        g.drawRoundedRectangle (bounds, r, 1.0f);
    }

private:
    void timerCallback() override
    {
        analysis.extractLogSpectrum (spectrumDb, 96);
        if (limiter.consumeSafetyTriggered())
            safetyFlashFrames = 18;
        else if (safetyFlashFrames > 0)
            --safetyFlashFrames;
        repaint();
    }

    AudioAnalysisEngine& analysis;
    SafetyLimiter& limiter;
    GuiThemePreset theme;
    std::vector<float> spectrumDb;
    int safetyFlashFrames = 0;
};

} // namespace vvst
