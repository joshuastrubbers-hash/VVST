#include "LookAndFeelVVST.h"
#include <cmath>

namespace vvst
{

LookAndFeelVVST::LookAndFeelVVST()
{
    setTheme (getThemePresetById ("studio_dark"));
}

void LookAndFeelVVST::setTheme (const GuiThemePreset& newTheme)
{
    theme = newTheme;

    setColour (juce::ResizableWindow::backgroundColourId, theme.bgPrimary);
    setColour (juce::Label::textColourId, theme.textPrimary);
    setColour (juce::TextButton::buttonColourId, theme.panelBg);
    setColour (juce::TextButton::buttonOnColourId, theme.accent);
    setColour (juce::TextButton::textColourOffId, theme.textPrimary);
    setColour (juce::TextButton::textColourOnId, theme.bgPrimary.contrasting (0.95f));
    setColour (juce::ComboBox::backgroundColourId, theme.panelBg);
    setColour (juce::ComboBox::outlineColourId, theme.panelBorder);
    setColour (juce::ComboBox::textColourId, theme.textPrimary);
    setColour (juce::ComboBox::arrowColourId, theme.accent);
    setColour (juce::PopupMenu::backgroundColourId, theme.bgSecondary);
    setColour (juce::PopupMenu::textColourId, theme.textPrimary);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, theme.accent);
    setColour (juce::PopupMenu::highlightedTextColourId, theme.bgPrimary.contrasting (0.95f));
    setColour (juce::TextEditor::backgroundColourId, theme.scopeBg);
    setColour (juce::TextEditor::textColourId, theme.textPrimary);
    setColour (juce::TextEditor::outlineColourId, theme.panelBorder);
    setColour (juce::TextEditor::focusedOutlineColourId, theme.accent);
    setColour (juce::ScrollBar::thumbColourId, theme.panelBorder.brighter (0.35f));
}

juce::Font LookAndFeelVVST::makeFont (float height, bool bold) const
{
    if (theme.useMonospace)
        return juce::Font (juce::Font::getDefaultMonospacedFontName(), height, bold ? juce::Font::bold : juce::Font::plain);
    return juce::Font (height, bold ? juce::Font::bold : juce::Font::plain);
}

void LookAndFeelVVST::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                        float sliderPos, float rotaryStartAngle,
                                        float rotaryEndAngle, juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<float> (static_cast<float> (x), static_cast<float> (y),
                                                static_cast<float> (width), static_cast<float> (height)).reduced (4.0f);
    const float radius = std::min (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const float cx = bounds.getCentreX();
    const float cy = bounds.getCentreY();
    const float angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

    const bool hovered = slider.isMouseOverOrDragging();
    const auto accentCol = hovered ? theme.accent.brighter (0.18f) : theme.accent;

    // Background track arc
    const float arcR = radius - 3.0f;
    const float strokeW = std::max (2.5f, radius * 0.12f);

    juce::Path trackPath;
    trackPath.addCentredArc (cx, cy, arcR, arcR, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
    g.setColour (theme.knobTrack);
    g.strokePath (trackPath, juce::PathStrokeType (strokeW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Active value arc
    if (sliderPos > 0.001f)
    {
        juce::Path valPath;
        valPath.addCentredArc (cx, cy, arcR, arcR, 0.0f, rotaryStartAngle, angle, true);

        if (theme.glowStrength > 0.15f)
        {
            g.setColour (accentCol.withAlpha (theme.glowStrength * 0.35f));
            g.strokePath (valPath, juce::PathStrokeType (strokeW * 2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        if (theme.knobStyle == KnobStyle::RetroCrt)
        {
            const int ticks = 18;
            for (int i = 0; i <= ticks; ++i)
            {
                const float frac = static_cast<float> (i) / static_cast<float> (ticks);
                if (frac > sliderPos + 0.001f) break;
                const float a = rotaryStartAngle + frac * (rotaryEndAngle - rotaryStartAngle) - juce::MathConstants<float>::halfPi;
                g.setColour (accentCol);
                g.drawLine (cx + std::cos (a) * (arcR - 3.0f), cy + std::sin (a) * (arcR - 3.0f),
                            cx + std::cos (a) * (arcR + 2.0f), cy + std::sin (a) * (arcR + 2.0f), 2.0f);
            }
        }
        else
        {
            g.setColour (accentCol);
            g.strokePath (valPath, juce::PathStrokeType (strokeW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }

    // Inner knob cap styled per GUI Theme Preset
    const float bodyR = radius * 0.72f;
    const auto bodyRect = juce::Rectangle<float> (cx - bodyR, cy - bodyR, bodyR * 2.0f, bodyR * 2.0f);

    if (theme.knobStyle == KnobStyle::VintageHardware)
    {
        // Brushed metallic gradient + notched ticks
        juce::ColourGradient grad (theme.knobBody.brighter (0.28f), cx - bodyR, cy - bodyR,
                                   theme.knobBody.darker (0.45f), cx + bodyR, cy + bodyR, false);
        g.setGradientFill (grad);
        g.fillEllipse (bodyRect);
        g.setColour (theme.panelBorder.brighter (0.2f));
        g.drawEllipse (bodyRect, 1.5f);

        const auto innerCap = bodyRect.reduced (bodyR * 0.22f);
        g.setColour (theme.knobBody.brighter (0.12f));
        g.fillEllipse (innerCap);
    }
    else if (theme.knobStyle == KnobStyle::MinimalBraun)
    {
        // Dieter Rams matte flat cylinder
        g.setColour (theme.knobBody);
        g.fillEllipse (bodyRect);
        g.setColour (theme.knobBody.brighter (0.15f));
        g.drawEllipse (bodyRect.reduced (0.8f), 1.0f);
    }
    else if (theme.knobStyle == KnobStyle::CyberNeon)
    {
        g.setColour (theme.knobBody);
        g.fillEllipse (bodyRect);
        g.setColour (hovered ? theme.accentSecondary : theme.panelBorder.brighter (0.25f));
        g.drawEllipse (bodyRect, 1.4f);
    }
    else
    {
        juce::ColourGradient grad (theme.knobBody.brighter (0.18f), cx, cy - bodyR,
                                   theme.knobBody.darker (0.25f), cx, cy + bodyR, false);
        g.setGradientFill (grad);
        g.fillEllipse (bodyRect);
        g.setColour (hovered ? accentCol.withAlpha (0.7f) : theme.panelBorder);
        g.drawEllipse (bodyRect, 1.2f);
    }

    // Pointer indicator
    const float pAngle = angle - juce::MathConstants<float>::halfPi;
    const float innerDist = (theme.knobStyle == KnobStyle::MinimalBraun) ? bodyR * 0.22f : bodyR * 0.35f;
    const float outerDist = bodyR * 0.85f;
    const float x1 = cx + std::cos (pAngle) * innerDist;
    const float y1 = cy + std::sin (pAngle) * innerDist;
    const float x2 = cx + std::cos (pAngle) * outerDist;
    const float y2 = cy + std::sin (pAngle) * outerDist;

    g.setColour (theme.knobStyle == KnobStyle::MinimalBraun ? theme.accent : theme.textPrimary);
    g.drawLine (x1, y1, x2, y2, std::max (2.0f, radius * 0.08f));
}

void LookAndFeelVVST::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                                        float sliderPos, float /*minSliderPos*/, float /*maxSliderPos*/,
                                        const juce::Slider::SliderStyle style, juce::Slider& slider)
{
    const bool isVert = (style == juce::Slider::LinearVertical || style == juce::Slider::LinearBarVertical);
    const auto bounds = juce::Rectangle<float> (static_cast<float> (x), static_cast<float> (y),
                                                static_cast<float> (width), static_cast<float> (height));
    const bool hovered = slider.isMouseOverOrDragging();
    const auto accentCol = hovered ? theme.accent.brighter (0.15f) : theme.accent;

    if (isVert)
    {
        const float trackW = 6.0f;
        const auto track = juce::Rectangle<float> (bounds.getCentreX() - trackW * 0.5f, bounds.getY() + 6.0f,
                                                   trackW, bounds.getHeight() - 12.0f);
        g.setColour (theme.knobTrack);
        g.fillRoundedRectangle (track, 3.0f);

        const auto fillTop = juce::jlimit (track.getY(), track.getBottom(), sliderPos);
        const auto fill = track.withTop (fillTop);
        g.setColour (accentCol);
        g.fillRoundedRectangle (fill, 3.0f);

        const auto thumb = juce::Rectangle<float> (bounds.getCentreX() - 10.0f, fillTop - 5.0f, 20.0f, 10.0f);
        g.setColour (theme.knobBody.brighter (0.22f));
        g.fillRoundedRectangle (thumb, 3.0f);
        g.setColour (accentCol);
        g.drawRoundedRectangle (thumb, 3.0f, 1.2f);
    }
    else
    {
        const float trackH = 6.0f;
        const auto track = juce::Rectangle<float> (bounds.getX() + 6.0f, bounds.getCentreY() - trackH * 0.5f,
                                                   bounds.getWidth() - 12.0f, trackH);
        g.setColour (theme.knobTrack);
        g.fillRoundedRectangle (track, 3.0f);

        const auto fillRight = juce::jlimit (track.getX(), track.getRight(), sliderPos);
        const auto fill = track.withRight (fillRight);
        g.setColour (accentCol);
        g.fillRoundedRectangle (fill, 3.0f);

        const auto thumb = juce::Rectangle<float> (fillRight - 6.0f, bounds.getCentreY() - 9.0f, 12.0f, 18.0f);
        g.setColour (theme.knobBody.brighter (0.22f));
        g.fillRoundedRectangle (thumb, 3.0f);
        g.setColour (accentCol);
        g.drawRoundedRectangle (thumb, 3.0f, 1.2f);
    }
}

void LookAndFeelVVST::drawButtonBackground (juce::Graphics& g, juce::Button& button,
                                            const juce::Colour& backgroundColour,
                                            bool hovered, bool down)
{
    auto bounds = button.getLocalBounds().toFloat().reduced (1.0f);
    const bool toggled = button.getToggleState();

    auto fill = toggled ? theme.accent : backgroundColour;
    if (down) fill = fill.darker (0.15f);
    else if (hovered) fill = fill.brighter (0.12f);

    const float r = std::min (theme.cornerRadius, bounds.getHeight() * 0.35f);
    g.setColour (fill);
    g.fillRoundedRectangle (bounds, r);

    g.setColour (toggled ? theme.accent.brighter (0.25f) : theme.panelBorder);
    g.drawRoundedRectangle (bounds, r, 1.0f);
}

void LookAndFeelVVST::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button,
                                        bool hovered, bool /*down*/)
{
    const auto bounds = button.getLocalBounds().toFloat().reduced (2.0f);
    const bool on = button.getToggleState();

    const float pillW = 36.0f;
    const float pillH = 20.0f;
    const auto pill = juce::Rectangle<float> (bounds.getX() + 2.0f, bounds.getCentreY() - pillH * 0.5f, pillW, pillH);

    g.setColour (on ? theme.accent : theme.knobTrack);
    g.fillRoundedRectangle (pill, pillH * 0.5f);
    g.setColour (hovered ? theme.accent.brighter (0.2f) : theme.panelBorder);
    g.drawRoundedRectangle (pill, pillH * 0.5f, 1.1f);

    const float dotD = pillH - 6.0f;
    const float dotX = on ? (pill.getRight() - dotD - 3.0f) : (pill.getX() + 3.0f);
    g.setColour (on ? theme.bgPrimary.contrasting (0.95f) : theme.textMuted);
    g.fillEllipse (dotX, pill.getCentreY() - dotD * 0.5f, dotD, dotD);

    g.setColour (theme.textPrimary);
    g.setFont (makeFont (12.5f, on));
    g.drawFittedText (button.getButtonText(),
                      bounds.withLeft (pill.getRight() + 8.0f).toNearestInt(),
                      juce::Justification::centredLeft, 1);
}

void LookAndFeelVVST::drawComboBox (juce::Graphics& g, int width, int height, bool /*isButtonDown*/,
                                    int buttonX, int buttonY, int buttonW, int buttonH,
                                    juce::ComboBox& box)
{
    const auto bounds = juce::Rectangle<float> (0.0f, 0.0f, static_cast<float> (width), static_cast<float> (height)).reduced (1.0f);
    const float r = std::min (theme.cornerRadius, bounds.getHeight() * 0.35f);
    g.setColour (theme.panelBg);
    g.fillRoundedRectangle (bounds, r);
    g.setColour (box.hasKeyboardFocus (false) ? theme.accent : theme.panelBorder);
    g.drawRoundedRectangle (bounds, r, 1.0f);

    juce::Path arrow;
    const float cx = static_cast<float> (buttonX + buttonW / 2);
    const float cy = static_cast<float> (buttonY + buttonH / 2);
    arrow.addTriangle (cx - 4.0f, cy - 2.0f, cx + 4.0f, cy - 2.0f, cx, cy + 3.5f);
    g.setColour (theme.accent);
    g.fillPath (arrow);
}

void LookAndFeelVVST::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    g.fillAll (theme.bgSecondary);
    g.setColour (theme.panelBorder);
    g.drawRect (0, 0, width, height, 1);
}

juce::Font LookAndFeelVVST::getTextButtonFont (juce::TextButton&, int buttonHeight)
{
    return makeFont (juce::jlimit (10.5f, 13.5f, static_cast<float> (buttonHeight) * 0.52f), true);
}

juce::Font LookAndFeelVVST::getComboBoxFont (juce::ComboBox&)
{
    return makeFont (12.0f, false);
}

} // namespace vvst
