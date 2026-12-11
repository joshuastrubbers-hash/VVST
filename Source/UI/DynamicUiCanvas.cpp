#include "DynamicUiCanvas.h"
#include <cmath>

namespace vvst
{

namespace
{

// 2D XY Pad widget bound to TWO VST3 automatable parameters simultaneously!
class XyPadWidget final : public juce::Component
{
public:
    XyPadWidget (DynamicSlotParameter* paramX, DynamicSlotParameter* paramY,
                 const juce::String& titleText, const GuiThemePreset& t)
        : pX (paramX), pY (paramY), title (titleText), theme (t)
    {
        if (pX)
            attachX = std::make_unique<juce::ParameterAttachment> (*pX, [this] (float v) { normX = v; repaint(); });
        if (pY)
            attachY = std::make_unique<juce::ParameterAttachment> (*pY, [this] (float v) { normY = v; repaint(); });
        if (attachX) attachX->sendInitialUpdate();
        if (attachY) attachY->sendInitialUpdate();
    }

    void setTheme (const GuiThemePreset& t) { theme = t; repaint(); }
    int getPrimaryParamIndex() const noexcept { return pX ? pX->getParameterIndex() : -1; }

    void paint (juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat().reduced (2.0f);
        auto pad = bounds.withTrimmedTop (18.0f).withTrimmedBottom (18.0f);

        g.setColour (theme.textPrimary);
        g.setFont (juce::Font (11.5f, juce::Font::bold));
        g.drawText (title, bounds.withHeight (17.0f).toNearestInt(), juce::Justification::centredLeft, true);

        g.setColour (theme.scopeBg);
        g.fillRoundedRectangle (pad, theme.cornerRadius * 0.75f);

        // Crosshair grid
        g.setColour (theme.scopeGrid.withAlpha (0.65f));
        g.drawVerticalLine (static_cast<int> (pad.getCentreX()), pad.getY(), pad.getBottom());
        g.drawHorizontalLine (static_cast<int> (pad.getCentreY()), pad.getX(), pad.getRight());

        const float px = pad.getX() + normX * pad.getWidth();
        const float py = pad.getBottom() - normY * pad.getHeight();

        // Active crosshair lines
        g.setColour (theme.accent.withAlpha (0.45f));
        g.drawVerticalLine (static_cast<int> (px), pad.getY(), pad.getBottom());
        g.drawHorizontalLine (static_cast<int> (py), pad.getX(), pad.getRight());

        // Glowing puck
        if (theme.glowStrength > 0.1f)
        {
            g.setColour (theme.accent.withAlpha (0.28f));
            g.fillEllipse (px - 12.0f, py - 12.0f, 24.0f, 24.0f);
        }
        g.setColour (theme.accent);
        g.fillEllipse (px - 6.0f, py - 6.0f, 12.0f, 12.0f);
        g.setColour (theme.textPrimary);
        g.drawEllipse (px - 6.0f, py - 6.0f, 12.0f, 12.0f, 1.5f);

        g.setColour (theme.panelBorder);
        g.drawRoundedRectangle (pad, theme.cornerRadius * 0.75f, 1.0f);

        // Bottom live readout
        juce::String readout;
        if (pX) readout << pX->getText (normX, 16);
        if (pY) readout << "  /  " << pY->getText (normY, 16);
        g.setColour (theme.textMuted);
        g.setFont (juce::Font (10.5f));
        g.drawText (readout, bounds.withTop (bounds.getBottom() - 17.0f).toNearestInt(),
                    juce::Justification::centred, true);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (attachX) attachX->beginGesture();
        if (attachY) attachY->beginGesture();
        updateFromPoint (e.position);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        updateFromPoint (e.position);
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (attachX) attachX->endGesture();
        if (attachY) attachY->endGesture();
    }

    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        if (pX && attachX) attachX->setValueAsCompleteGesture (pX->getDefaultValue());
        if (pY && attachY) attachY->setValueAsCompleteGesture (pY->getDefaultValue());
    }

private:
    void updateFromPoint (juce::Point<float> pt)
    {
        auto pad = getLocalBounds().toFloat().reduced (2.0f).withTrimmedTop (18.0f).withTrimmedBottom (18.0f);
        if (pad.getWidth() < 4.0f || pad.getHeight() < 4.0f) return;
        const float nx = juce::jlimit (0.0f, 1.0f, (pt.x - pad.getX()) / pad.getWidth());
        const float ny = juce::jlimit (0.0f, 1.0f, (pad.getBottom() - pt.y) / pad.getHeight());
        if (attachX) attachX->setValueAsPartOfGesture (nx);
        if (attachY) attachY->setValueAsPartOfGesture (ny);
    }

    DynamicSlotParameter* pX = nullptr;
    DynamicSlotParameter* pY = nullptr;
    juce::String title;
    GuiThemePreset theme;
    std::unique_ptr<juce::ParameterAttachment> attachX;
    std::unique_ptr<juce::ParameterAttachment> attachY;
    float normX = 0.5f;
    float normY = 0.5f;
};

// Standard single-parameter widget wrapper (Knob, HSlider, VSlider, Toggle, Selector)
class BoundWidget final : public juce::Component
{
public:
    BoundWidget (const UiWidgetSpec& specIn, DynamicSlotParameter* paramIn, const GuiThemePreset& t)
        : widgetSpec (specIn), param (paramIn), theme (t)
    {
        titleLabel.setText (specIn.label.isNotEmpty() ? specIn.label : (param ? param->getName (32) : ""),
                            juce::dontSendNotification);
        titleLabel.setJustificationType (juce::Justification::centred);
        titleLabel.setFont (juce::Font (11.5f, juce::Font::bold));
        addAndMakeVisible (titleLabel);

        valueLabel.setJustificationType (juce::Justification::centred);
        valueLabel.setFont (juce::Font (10.5f));
        addAndMakeVisible (valueLabel);

        if (param == nullptr)
            return;

        if (specIn.type == "toggle")
        {
            toggle = std::make_unique<juce::ToggleButton> (specIn.label);
            addAndMakeVisible (*toggle);
            titleLabel.setVisible (false);
            valueLabel.setVisible (false);
            buttonAttach = std::make_unique<juce::ButtonParameterAttachment> (*param, *toggle);
        }
        else if (specIn.type == "selector")
        {
            combo = std::make_unique<juce::ComboBox>();
            const auto meta = param->getMetaCopy();
            if (! meta.choices.isEmpty())
            {
                for (int i = 0; i < meta.choices.size(); ++i)
                    combo->addItem (meta.choices[i], i + 1);
            }
            else
            {
                combo->addItem ("Mode A", 1);
                combo->addItem ("Mode B", 2);
            }
            addAndMakeVisible (*combo);
            valueLabel.setVisible (false);

            const int numChoices = std::max (2, combo->getNumItems());
            paramAttach = std::make_unique<juce::ParameterAttachment> (*param, [this, numChoices] (float norm)
            {
                const int idx = juce::jlimit (0, numChoices - 1, juce::roundToInt (norm * static_cast<float> (numChoices - 1)));
                if (combo) combo->setSelectedItemIndex (idx, juce::dontSendNotification);
            });
            combo->onChange = [this, numChoices]
            {
                if (paramAttach && combo)
                {
                    const float norm = static_cast<float> (combo->getSelectedItemIndex()) / static_cast<float> (numChoices - 1);
                    paramAttach->setValueAsCompleteGesture (norm);
                }
            };
            paramAttach->sendInitialUpdate();
        }
        else
        {
            slider = std::make_unique<juce::Slider>();
            if (specIn.type == "hslider")
                slider->setSliderStyle (juce::Slider::LinearHorizontal);
            else if (specIn.type == "vslider")
                slider->setSliderStyle (juce::Slider::LinearVertical);
            else
                slider->setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);

            slider->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            slider->setRange (0.0, 1.0, 0.0005);
            slider->setDoubleClickReturnValue (true, param->getDefaultValue());
            slider->setPopupDisplayEnabled (false, false, nullptr);
            addAndMakeVisible (*slider);

            sliderAttach = std::make_unique<juce::SliderParameterAttachment> (*param, *slider);
            slider->onValueChange = [this] { refreshValueText(); };
            refreshValueText();
        }

        applyThemeColours();
    }

    void setTheme (const GuiThemePreset& t)
    {
        theme = t;
        applyThemeColours();
        repaint();
    }

    int getParamIndex() const noexcept { return param ? param->getParameterIndex() : -1; }
    bool ownsComponent (const juce::Component& c) const noexcept
    {
        return &c == this || (slider && &c == slider.get()) || (toggle && &c == toggle.get()) || (combo && &c == combo.get());
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (3);
        if (toggle)
        {
            toggle->setBounds (area.withSizeKeepingCentre (std::min (area.getWidth(), 150), 28));
            return;
        }
        if (combo)
        {
            titleLabel.setBounds (area.removeFromTop (18));
            combo->setBounds (area.withSizeKeepingCentre (std::min (area.getWidth(), 150), 26));
            return;
        }
        titleLabel.setBounds (area.removeFromTop (16));
        valueLabel.setBounds (area.removeFromBottom (15));
        if (slider)
            slider->setBounds (area);
    }

private:
    void applyThemeColours()
    {
        titleLabel.setColour (juce::Label::textColourId, theme.textPrimary);
        valueLabel.setColour (juce::Label::textColourId, theme.textMuted);
    }

    void refreshValueText()
    {
        if (param && slider)
            valueLabel.setText (param->getText (static_cast<float> (slider->getValue()), 20), juce::dontSendNotification);
    }

    UiWidgetSpec widgetSpec;
    DynamicSlotParameter* param = nullptr;
    GuiThemePreset theme;

    juce::Label titleLabel;
    juce::Label valueLabel;
    std::unique_ptr<juce::Slider> slider;
    std::unique_ptr<juce::ToggleButton> toggle;
    std::unique_ptr<juce::ComboBox> combo;
    std::unique_ptr<juce::SliderParameterAttachment> sliderAttach;
    std::unique_ptr<juce::ButtonParameterAttachment> buttonAttach;
    std::unique_ptr<juce::ParameterAttachment> paramAttach;
};

} // namespace

class DynamicUiCanvas::SectionCard final : public juce::Component
{
public:
    SectionCard (const UiSectionSpec& secSpec, const PluginSpec& fullSpec,
                 ParameterPool& pool, const GuiThemePreset& t)
        : spec (secSpec), theme (t)
    {
        for (const auto& w : secSpec.widgets)
        {
            const int slotX = fullSpec.findSlotForParamId (w.paramId);
            auto* pX = (slotX >= 0 && slotX < kMaxAutomatableSlots) ? pool.slots[static_cast<size_t> (slotX)] : nullptr;

            if (w.type == "xypad")
            {
                const int slotY = fullSpec.findSlotForParamId (w.paramIdY);
                auto* pY = (slotY >= 0 && slotY < kMaxAutomatableSlots) ? pool.slots[static_cast<size_t> (slotY)] : nullptr;
                auto pad = std::make_unique<XyPadWidget> (pX, pY, w.label, theme);
                addAndMakeVisible (*pad);
                xyPads.push_back (pad.get());
                items.push_back ({ std::move (pad), w.size, w.type, w.colSpan });
            }
            else
            {
                auto bw = std::make_unique<BoundWidget> (w, pX, theme);
                addAndMakeVisible (*bw);
                boundWidgets.push_back (bw.get());
                items.push_back ({ std::move (bw), w.size, w.type, w.colSpan });
            }
        }
    }

    void setTheme (const GuiThemePreset& t)
    {
        theme = t;
        for (auto* b : boundWidgets) b->setTheme (t);
        for (auto* xy : xyPads) xy->setTheme (t);
        repaint();
    }

    int findParamIndex (const juce::Component& c) const
    {
        for (auto* b : boundWidgets)
            if (b->ownsComponent (c))
                return b->getParamIndex();
        for (auto* xy : xyPads)
            if (xy == &c)
                return xy->getPrimaryParamIndex();
        return -1;
    }

    int getPreferredHeight (int /*availWidth*/) const
    {
        const int cols = juce::jlimit (1, 6, spec.columns);
        const int rows = std::max (1, (static_cast<int> (items.size()) + cols - 1) / cols);
        bool hasLargeOrXy = false;
        for (const auto& it : items)
            if (it.size == "lg" || it.type == "xypad" || it.type == "vslider")
                hasLargeOrXy = true;
        const int rowH = hasLargeOrXy ? 124 : 98;
        return 32 + rows * rowH + 10;
    }

    void paint (juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (theme.panelBg);
        g.fillRoundedRectangle (bounds, theme.cornerRadius);

        // Subtle brushed horizontal lines for Vintage Analog theme
        if (theme.drawBrushedMetal)
        {
            g.setColour (juce::Colours::white.withAlpha (0.025f));
            for (int y = 4; y < getHeight() - 4; y += 4)
                g.drawHorizontalLine (y, bounds.getX() + 4.0f, bounds.getRight() - 4.0f);
        }

        // Section header strip
        auto header = bounds.withHeight (24.0f).reduced (10.0f, 3.0f);
        auto accentCol = theme.accent;
        if (spec.accentHex.isNotEmpty())
            accentCol = juce::Colour::fromString (spec.accentHex);

        g.setColour (accentCol);
        g.fillRoundedRectangle (header.getX(), header.getCentreY() - 5.0f, 3.0f, 10.0f, 1.5f);

        g.setColour (theme.textMuted);
        g.setFont (juce::Font (11.0f, juce::Font::bold));
        g.drawText (spec.title.toUpperCase(), header.withTrimmedLeft (8.0f).toNearestInt(),
                    juce::Justification::centredLeft, true);

        g.setColour (theme.panelBorder);
        g.drawRoundedRectangle (bounds, theme.cornerRadius, 1.0f);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (8, 6).withTrimmedTop (22);
        if (items.empty()) return;

        const int cols = juce::jlimit (1, 6, spec.columns);
        const int rows = std::max (1, (static_cast<int> (items.size()) + cols - 1) / cols);
        const int cellW = std::max (60, area.getWidth() / cols);
        const int cellH = std::max (76, area.getHeight() / rows);

        for (size_t i = 0; i < items.size(); ++i)
        {
            const int r = static_cast<int> (i) / cols;
            const int c = static_cast<int> (i) % cols;
            const auto cell = juce::Rectangle<int> (area.getX() + c * cellW,
                                                    area.getY() + r * cellH,
                                                    cellW, cellH).reduced (4);
            items[i].comp->setBounds (cell);
        }
    }

private:
    struct Item
    {
        std::unique_ptr<juce::Component> comp;
        juce::String size;
        juce::String type;
        int colSpan = 1;
    };

    UiSectionSpec spec;
    GuiThemePreset theme;
    std::vector<Item> items;
    std::vector<BoundWidget*> boundWidgets;
    std::vector<XyPadWidget*> xyPads;
};

class DynamicUiCanvas::ContentHolder final : public juce::Component
{
public:
    void rebuild (const PluginSpec& spec, ParameterPool& pool, const GuiThemePreset& theme)
    {
        cards.clear();
        for (const auto& sec : spec.ui.sections)
        {
            auto card = std::make_unique<SectionCard> (sec, spec, pool, theme);
            addAndMakeVisible (*card);
            cards.push_back (std::move (card));
        }
        layoutForWidth (std::max (320, getWidth()));
    }

    void setTheme (const GuiThemePreset& theme)
    {
        for (auto& c : cards)
            c->setTheme (theme);
        repaint();
    }

    int findParamIndex (const juce::Component& comp) const
    {
        for (const auto& c : cards)
        {
            const int idx = c->findParamIndex (comp);
            if (idx >= 0) return idx;
        }
        return -1;
    }

    void layoutForWidth (int width)
    {
        const int pad = 6;
        int y = pad;
        const int cardW = std::max (200, width - pad * 2);
        for (auto& c : cards)
        {
            const int h = c->getPreferredHeight (cardW);
            c->setBounds (pad, y, cardW, h);
            y += h + 8;
        }
        setSize (width, std::max (y + pad, 160));
    }

private:
    std::vector<std::unique_ptr<SectionCard>> cards;
};

DynamicUiCanvas::DynamicUiCanvas (ParameterPool& poolRef)
    : pool (poolRef),
      theme (getThemePresetById ("studio_dark")),
      contentHolder (std::make_unique<ContentHolder>())
{
    viewport.setViewedComponent (contentHolder.get(), false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);
}

DynamicUiCanvas::~DynamicUiCanvas() = default;

void DynamicUiCanvas::rebuildFromSpec (const PluginSpec& spec, const GuiThemePreset& newTheme)
{
    currentSpec = spec;
    theme = newTheme;
    contentHolder->rebuild (currentSpec, pool, theme);
    resized();
}

void DynamicUiCanvas::setTheme (const GuiThemePreset& newTheme)
{
    theme = newTheme;
    contentHolder->setTheme (theme);
    repaint();
}

int DynamicUiCanvas::findParameterIndexForComponent (const juce::Component& comp) const
{
    return contentHolder ? contentHolder->findParamIndex (comp) : -1;
}

void DynamicUiCanvas::paint (juce::Graphics& g)
{
    g.fillAll (theme.bgPrimary);
}

void DynamicUiCanvas::resized()
{
    viewport.setBounds (getLocalBounds());
    const int availW = std::max (220, getWidth() - (viewport.isVerticalScrollBarShown() ? 14 : 2));
    contentHolder->layoutForWidth (availW);
}

} // namespace vvst
