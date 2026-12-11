#pragma once

#include "../Common/PluginSpec.h"
#include "../Common/ThemePresets.h"
#include "../Plugin/ParameterPool.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>
#include <vector>

namespace vvst
{

// Dynamically builds and lays out all AI-generated controls & sections,
// attaching every widget directly to its VST3 DynamicSlotParameter for full FL Studio automation.
class DynamicUiCanvas final : public juce::Component
{
public:
    explicit DynamicUiCanvas (ParameterPool& poolRef);
    ~DynamicUiCanvas() override;

    void rebuildFromSpec (const PluginSpec& spec, const GuiThemePreset& theme);
    void setTheme (const GuiThemePreset& newTheme);

    // Maps any child component back to its JUCE AudioProcessorParameter index
    // (enables FL Studio VST3 right-click -> Create Automation Clip / Link to Controller)
    int findParameterIndexForComponent (const juce::Component& comp) const;

    void resized() override;
    void paint (juce::Graphics& g) override;

private:
    class SectionCard;
    class ContentHolder;

    ParameterPool& pool;
    GuiThemePreset theme;
    PluginSpec currentSpec;

    juce::Viewport viewport;
    std::unique_ptr<ContentHolder> contentHolder;
};

} // namespace vvst
