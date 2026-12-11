#include "GlobalConfig.h"

namespace vvst
{

juce::String GlobalConfig::getEffectiveApiKey() const
{
    if (geminiApiKey.trim().isNotEmpty())
        return geminiApiKey.trim();

    const auto envKey = juce::SystemStats::getEnvironmentVariable ("GEMINI_API_KEY", {});
    if (envKey.trim().isNotEmpty())
        return envKey.trim();

    return juce::SystemStats::getEnvironmentVariable ("GOOGLE_API_KEY", {}).trim();
}

juce::String GlobalConfig::combineManuals (const juce::String& globalManual, const juce::String& localManual)
{
    juce::String combined;
    if (globalManual.trim().isNotEmpty())
    {
        combined << "=== GLOBAL DEFAULT BEHAVIOR MANUAL ===\n"
                 << globalManual.trim() << "\n";
    }
    if (localManual.trim().isNotEmpty())
    {
        if (combined.isNotEmpty())
            combined << "\n";
        combined << "=== LOCAL PLUGIN INSTANCE MANUAL (HIGHEST PRIORITY FOR THIS INSTANCE) ===\n"
                 << localManual.trim() << "\n";
    }
    return combined;
}

juce::File GlobalConfigStore::getConfigDirectory()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("VVST");
    if (! dir.exists())
        dir.createDirectory();
    return dir;
}

juce::File GlobalConfigStore::getConfigFile()
{
    return getConfigDirectory().getChildFile ("config.json");
}

juce::File GlobalConfigStore::getPresetsDirectory()
{
    auto dir = getConfigDirectory().getChildFile ("Presets");
    if (! dir.exists())
        dir.createDirectory();
    return dir;
}

juce::var GlobalConfigStore::toVar (const GlobalConfig& config)
{
    auto* obj = new juce::DynamicObject();
    obj->setProperty ("schemaVersion", 1);
    obj->setProperty ("geminiApiKey", config.geminiApiKey);
    obj->setProperty ("geminiModel", config.geminiModel);
    obj->setProperty ("defaultGlobalManual", config.defaultGlobalManual);
    obj->setProperty ("defaultThemeId", config.defaultThemeId);
    obj->setProperty ("showChatByDefault", config.showChatByDefault);
    obj->setProperty ("maxSelfHealRetries", config.maxSelfHealRetries);
    return juce::var (obj);
}

GlobalConfig GlobalConfigStore::fromVar (const juce::var& v)
{
    GlobalConfig cfg;
    if (auto* obj = v.getDynamicObject())
    {
        if (obj->hasProperty ("geminiApiKey"))
            cfg.geminiApiKey = obj->getProperty ("geminiApiKey").toString();
        if (obj->hasProperty ("geminiModel"))
        {
            const auto m = obj->getProperty ("geminiModel").toString().trim();
            if (m.isNotEmpty())
                cfg.geminiModel = m;
        }
        if (obj->hasProperty ("defaultGlobalManual"))
            cfg.defaultGlobalManual = obj->getProperty ("defaultGlobalManual").toString();
        if (obj->hasProperty ("defaultThemeId"))
        {
            const auto t = obj->getProperty ("defaultThemeId").toString().trim();
            if (t.isNotEmpty())
                cfg.defaultThemeId = t;
        }
        if (obj->hasProperty ("showChatByDefault"))
            cfg.showChatByDefault = static_cast<bool> (obj->getProperty ("showChatByDefault"));
        if (obj->hasProperty ("maxSelfHealRetries"))
            cfg.maxSelfHealRetries = juce::jlimit (0, 4, static_cast<int> (obj->getProperty ("maxSelfHealRetries")));
    }
    return cfg;
}

GlobalConfig GlobalConfigStore::load (const juce::File& customFile)
{
    const auto file = (customFile != juce::File()) ? customFile : getConfigFile();
    if (! file.existsAsFile())
        return GlobalConfig {};

    juce::var parsed;
    if (juce::JSON::parse (file.loadFileAsString(), parsed).failed())
        return GlobalConfig {};

    return fromVar (parsed);
}

bool GlobalConfigStore::save (const GlobalConfig& config, const juce::File& customFile)
{
    const auto file = (customFile != juce::File()) ? customFile : getConfigFile();
    auto parent = file.getParentDirectory();
    if (! parent.exists())
        parent.createDirectory();

    const auto json = juce::JSON::toString (toVar (config), false);
    return file.replaceWithText (json);
}

} // namespace vvst
