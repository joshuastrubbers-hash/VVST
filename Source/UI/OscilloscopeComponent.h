#pragma once

#include "../DSP/AudioAnalysis.h"
#include "../Common/ThemePresets.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace vvst
{

// Pitch-synchronized 5-period oscilloscope with automatic vertical zoom.
// Always locks to the fundamental pitch via NSDF + rising zero-crossing interpolation
// and frames EXACTLY 5 full periods of the audio signal with smooth auto-zoom.
class OscilloscopeComponent final : public juce::Component,
                                    private juce::Timer
{
public:
    explicit OscilloscopeComponent (AudioAnalysisEngine& analysisEngine)
        : analysis (analysisEngine),
          theme (getThemePresetById ("studio_dark"))
    {
        startTimerHz (60);
    }

    ~OscilloscopeComponent() override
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

        // Scope screen background
        g.setColour (theme.scopeBg);
        g.fillRoundedRectangle (bounds, r);

        const auto plot = bounds.reduced (8.0f, 22.0f).withBottom (bounds.getBottom() - 8.0f);

        // Horizontal grid lines (+50%, 0, -50%)
        g.setColour (theme.scopeGrid.withAlpha (0.75f));
        g.drawHorizontalLine (static_cast<int> (plot.getCentreY()), plot.getX(), plot.getRight());
        g.setColour (theme.scopeGrid.withAlpha (0.4f));
        g.drawHorizontalLine (static_cast<int> (plot.getY() + plot.getHeight() * 0.25f), plot.getX(), plot.getRight());
        g.drawHorizontalLine (static_cast<int> (plot.getY() + plot.getHeight() * 0.75f), plot.getX(), plot.getRight());

        // 5 exact period vertical division gridlines (0T, 1T, 2T, 3T, 4T, 5T)
        for (int p = 1; p < 5; ++p)
        {
            const float x = plot.getX() + plot.getWidth() * (static_cast<float> (p) / 5.0f);
            g.setColour (theme.scopeGrid.withAlpha (0.85f));
            g.drawVerticalLine (static_cast<int> (x), plot.getY(), plot.getBottom());

            g.setColour (theme.textMuted.withAlpha (0.55f));
            g.setFont (juce::Font (9.5f));
            g.drawText (juce::String (p) + "T", static_cast<int> (x) - 10, static_cast<int> (plot.getBottom()) - 12,
                        20, 12, juce::Justification::centred);
        }

        // Subtle CRT scanlines if enabled by theme preset
        if (theme.drawScanlines)
        {
            g.setColour (juce::Colours::black.withAlpha (0.22f));
            for (int sy = static_cast<int> (bounds.getY()); sy < static_cast<int> (bounds.getBottom()); sy += 3)
                g.drawHorizontalLine (sy, bounds.getX(), bounds.getRight());
        }

        // Waveform path (EXACTLY 5 periods)
        const auto& pts = frame.samples;
        if (! pts.empty())
        {
            juce::Path wave;
            const int n = static_cast<int> (pts.size());
            const float midY = plot.getCentreY();
            const float halfH = plot.getHeight() * 0.48f;

            for (int i = 0; i < n; ++i)
            {
                const float x = plot.getX() + plot.getWidth() * (static_cast<float> (i) / static_cast<float> (n - 1));
                const float y = midY - pts[static_cast<size_t> (i)] * halfH;
                if (i == 0) wave.startNewSubPath (x, y);
                else wave.lineTo (x, y);
            }

            // Soft glow outer bloom
            if (theme.glowStrength > 0.1f)
            {
                g.setColour (theme.scopeTrace.withAlpha (theme.glowStrength * 0.28f));
                g.strokePath (wave, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }

            // Crisp bright trace
            g.setColour (theme.scopeTrace);
            g.strokePath (wave, juce::PathStrokeType (1.85f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // Top HUD bar: 5 PERIODS badge + lock status + pitch/note + auto zoom
        const auto hud = bounds.reduced (8.0f, 3.0f).withHeight (17.0f);
        const auto monoFont = juce::Font (juce::Font::getDefaultMonospacedFontName(), 10.5f, juce::Font::bold);
        g.setFont (monoFont);

        // Lock status LED
        g.setColour (frame.pitchLocked ? theme.meterOk : theme.textMuted.withAlpha (0.6f));
        g.fillEllipse (hud.getX(), hud.getCentreY() - 3.5f, 7.0f, 7.0f);

        juce::String leftHud = "5 PERIODS";
        if (frame.hasSignal)
            leftHud << "  |  " << juce::String (frame.detectedHz, 1) << " Hz (" << frame.noteName << ")";
        else
            leftHud << "  |  IDLE";

        g.setColour (theme.textPrimary.withAlpha (0.9f));
        g.drawText (leftHud, hud.withLeft (hud.getX() + 12.0f).toNearestInt(), juce::Justification::centredLeft, false);

        juce::String rightHud;
        rightHud << juce::String (frame.windowMs, 2) << " ms  |  ZOOM x" << juce::String (frame.verticalScale, 2);
        g.setColour (theme.textMuted);
        g.drawText (rightHud, hud.toNearestInt(), juce::Justification::centredRight, false);

        // Outer border
        g.setColour (theme.panelBorder);
        g.drawRoundedRectangle (bounds, r, 1.0f);
    }

private:
    void timerCallback() override
    {
        const int numPts = juce::jlimit (256, 768, getWidth());
        frame = analysis.extractFivePeriodFrame (numPts);
        repaint();
    }

    AudioAnalysisEngine& analysis;
    GuiThemePreset theme;
    FivePeriodScopeFrame frame;
};

} // namespace vvst
