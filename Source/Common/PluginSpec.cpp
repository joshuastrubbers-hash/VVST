#include "PluginSpec.h"
#include <set>
#include <algorithm>
#include <cmath>

namespace vvst
{

const ParamDef* PluginSpec::findParamById (const juce::String& id) const noexcept
{
    for (const auto& p : parameters)
        if (p.id == id)
            return &p;
    return nullptr;
}

const ParamDef* PluginSpec::findParamBySlot (int slot) const noexcept
{
    for (const auto& p : parameters)
        if (p.slot == slot)
            return &p;
    return nullptr;
}

int PluginSpec::findSlotForParamId (const juce::String& id) const noexcept
{
    if (const auto* p = findParamById (id))
        return p->slot;
    return -1;
}

juce::String ValidationResult::toSummary() const
{
    juce::String s;
    for (const auto& e : errors)
        s << "ERROR: " << e << "\n";
    for (const auto& w : warnings)
        s << "WARN: " << w << "\n";
    return s.trim();
}

static juce::var paramDefToVar (const ParamDef& p)
{
    auto* obj = new juce::DynamicObject();
    obj->setProperty ("slot", p.slot);
    obj->setProperty ("id", p.id);
    obj->setProperty ("name", p.name);
    obj->setProperty ("unit", p.unit);
    obj->setProperty ("type", p.type);
    obj->setProperty ("min", p.minValue);
    obj->setProperty ("max", p.maxValue);
    obj->setProperty ("default", p.defaultValue);
    obj->setProperty ("skew", p.skew);
    if (! p.choices.isEmpty())
    {
        juce::Array<juce::var> arr;
        for (const auto& c : p.choices)
            arr.add (c);
        obj->setProperty ("choices", arr);
    }
    return juce::var (obj);
}

static juce::var nodeParamBindingToVar (const NodeParamBinding& b)
{
    if (b.isBoundToParam)
    {
        auto* obj = new juce::DynamicObject();
        obj->setProperty ("param", b.paramId);
        if (std::abs (b.scale - 1.0f) > 1e-5f)
            obj->setProperty ("scale", b.scale);
        if (std::abs (b.offset) > 1e-5f)
            obj->setProperty ("offset", b.offset);
        return juce::var (obj);
    }
    if (b.stringValue.isNotEmpty())
        return juce::var (b.stringValue);
    return juce::var (b.constantValue);
}

static juce::var dspNodeToVar (const DspNodeSpec& n)
{
    auto* obj = new juce::DynamicObject();
    obj->setProperty ("id", n.id);
    obj->setProperty ("type", n.type);
    if (! n.inputs.isEmpty())
    {
        juce::Array<juce::var> ins;
        for (const auto& in : n.inputs)
            ins.add (in);
        obj->setProperty ("inputs", ins);
    }
    auto* pObj = new juce::DynamicObject();
    for (const auto& [k, v] : n.params)
        pObj->setProperty (k, nodeParamBindingToVar (v));
    obj->setProperty ("params", juce::var (pObj));
    if (std::abs (n.mix - 1.0f) > 1e-4f)
        obj->setProperty ("mix", n.mix);
    if (n.bypassed)
        obj->setProperty ("bypassed", true);
    return juce::var (obj);
}

juce::var pluginSpecToVar (const PluginSpec& spec, bool includeChatHistory)
{
    auto* root = new juce::DynamicObject();
    root->setProperty ("schemaVersion", spec.schemaVersion);
    root->setProperty ("name", spec.name);
    root->setProperty ("subtitle", spec.subtitle);
    root->setProperty ("description", spec.description);
    root->setProperty ("mode", spec.mode);
    root->setProperty ("themeId", spec.themeId);
    root->setProperty ("localManual", spec.localManual);

    // Parameters
    juce::Array<juce::var> paramsArr;
    for (const auto& p : spec.parameters)
        paramsArr.add (paramDefToVar (p));
    root->setProperty ("parameters", paramsArr);

    // DSP
    auto* dspObj = new juce::DynamicObject();
    dspObj->setProperty ("polyphony", spec.dsp.polyphony);
    dspObj->setProperty ("glideMs", spec.dsp.glideMs);
    dspObj->setProperty ("monoLegato", spec.dsp.monoLegato);

    juce::Array<juce::var> vNodes;
    for (const auto& n : spec.dsp.voiceNodes)
        vNodes.add (dspNodeToVar (n));
    dspObj->setProperty ("voiceNodes", vNodes);

    juce::Array<juce::var> fNodes;
    for (const auto& n : spec.dsp.fxNodes)
        fNodes.add (dspNodeToVar (n));
    dspObj->setProperty ("fxNodes", fNodes);

    juce::Array<juce::var> modsArr;
    for (const auto& m : spec.dsp.modulations)
    {
        auto* mObj = new juce::DynamicObject();
        mObj->setProperty ("source", m.source);
        mObj->setProperty ("targetNode", m.targetNode);
        mObj->setProperty ("targetParam", m.targetParam);
        mObj->setProperty ("amount", m.amount);
        if (m.amountParamId.isNotEmpty())
            mObj->setProperty ("amountParam", m.amountParamId);
        mObj->setProperty ("bipolar", m.bipolar);
        modsArr.add (juce::var (mObj));
    }
    dspObj->setProperty ("modulations", modsArr);
    root->setProperty ("dsp", juce::var (dspObj));

    // UI
    auto* uiObj = new juce::DynamicObject();
    uiObj->setProperty ("showOscilloscope", spec.ui.showOscilloscope);
    uiObj->setProperty ("showSpectrum", spec.ui.showSpectrum);
    juce::Array<juce::var> secArr;
    for (const auto& sec : spec.ui.sections)
    {
        auto* sObj = new juce::DynamicObject();
        sObj->setProperty ("title", sec.title);
        sObj->setProperty ("columns", sec.columns);
        if (sec.accentHex.isNotEmpty())
            sObj->setProperty ("accentHex", sec.accentHex);
        juce::Array<juce::var> wArr;
        for (const auto& w : sec.widgets)
        {
            auto* wObj = new juce::DynamicObject();
            wObj->setProperty ("type", w.type);
            if (w.paramId.isNotEmpty())
                wObj->setProperty ("param", w.paramId);
            if (w.paramIdY.isNotEmpty())
                wObj->setProperty ("paramY", w.paramIdY);
            wObj->setProperty ("label", w.label);
            wObj->setProperty ("size", w.size);
            if (w.colSpan > 1)
                wObj->setProperty ("colSpan", w.colSpan);
            wArr.add (juce::var (wObj));
        }
        sObj->setProperty ("widgets", wArr);
        secArr.add (juce::var (sObj));
    }
    uiObj->setProperty ("sections", secArr);
    root->setProperty ("ui", juce::var (uiObj));

    // Chat history
    if (includeChatHistory)
    {
        juce::Array<juce::var> chatArr;
        for (const auto& msg : spec.chatHistory)
        {
            auto* cObj = new juce::DynamicObject();
            cObj->setProperty ("role", msg.role);
            cObj->setProperty ("text", msg.text);
            cObj->setProperty ("timestamp", msg.timestamp);
            if (msg.patchName.isNotEmpty())
                cObj->setProperty ("patchName", msg.patchName);
            chatArr.add (juce::var (cObj));
        }
        root->setProperty ("chatHistory", chatArr);
    }

    return juce::var (root);
}

juce::String pluginSpecToJson (const PluginSpec& spec, bool includeChatHistory, bool pretty)
{
    return juce::JSON::toString (pluginSpecToVar (spec, includeChatHistory), ! pretty);
}

static NodeParamBinding parseBinding (const juce::var& v)
{
    NodeParamBinding b;
    if (auto* obj = v.getDynamicObject())
    {
        if (obj->hasProperty ("param"))
        {
            b.isBoundToParam = true;
            b.paramId = obj->getProperty ("param").toString();
            b.scale = obj->hasProperty ("scale") ? static_cast<float> (obj->getProperty ("scale")) : 1.0f;
            b.offset = obj->hasProperty ("offset") ? static_cast<float> (obj->getProperty ("offset")) : 0.0f;
            return b;
        }
    }
    if (v.isString())
    {
        const auto s = v.toString();
        if (s.startsWith ("$"))
        {
            b.isBoundToParam = true;
            b.paramId = s.substring (1);
            return b;
        }
        b.stringValue = s;
        return b;
    }
    if (v.isBool())
    {
        b.constantValue = static_cast<bool> (v) ? 1.0f : 0.0f;
        return b;
    }
    b.constantValue = static_cast<float> (v);
    return b;
}

static DspNodeSpec parseNode (const juce::var& v)
{
    DspNodeSpec n;
    if (auto* obj = v.getDynamicObject())
    {
        n.id = obj->getProperty ("id").toString();
        n.type = obj->getProperty ("type").toString().toLowerCase().trim();
        if (auto* ins = obj->getProperty ("inputs").getArray())
            for (const auto& i : *ins)
                n.inputs.add (i.toString());
        if (auto* pObj = obj->getProperty ("params").getDynamicObject())
            for (const auto& prop : pObj->getProperties())
                n.params[prop.name.toString()] = parseBinding (prop.value);
        if (obj->hasProperty ("mix"))
            n.mix = juce::jlimit (0.0f, 1.0f, static_cast<float> (obj->getProperty ("mix")));
        if (obj->hasProperty ("bypassed"))
            n.bypassed = static_cast<bool> (obj->getProperty ("bypassed"));
    }
    return n;
}

static const std::set<juce::String>& getSupportedNodeTypes()
{
    static const std::set<juce::String> types = {
        "osc", "noise", "adsr", "lfo", "env_follower",
        "biquad", "svf", "comb", "formant",
        "saturator", "bitcrush", "waveshaper",
        "delay", "chorus", "phaser", "reverb", "granular",
        "compressor", "gate", "stereo", "gain", "ringmod"
    };
    return types;
}

ValidationResult validatePluginSpec (PluginSpec& spec)
{
    ValidationResult res;

    if (spec.name.trim().isEmpty())
        spec.name = "Untitled VVST";

    spec.mode = spec.mode.toLowerCase().trim();
    if (spec.mode != "effect" && spec.mode != "synth" && spec.mode != "hybrid")
    {
        res.warnings.add ("Unknown mode '" + spec.mode + "', defaulting to 'effect'.");
        spec.mode = "effect";
    }

    if (spec.themeId.trim().isEmpty())
        spec.themeId = "studio_dark";

    // Normalize & validate parameters
    if (spec.parameters.size() > static_cast<size_t> (kMaxAutomatableSlots))
    {
        res.warnings.add ("More than 64 parameters specified; truncating to 64 automatable slots.");
        spec.parameters.resize (kMaxAutomatableSlots);
    }

    std::set<int> usedSlots;
    std::set<juce::String> usedParamIds;
    for (size_t i = 0; i < spec.parameters.size(); ++i)
    {
        auto& p = spec.parameters[i];
        if (p.id.trim().isEmpty())
            p.id = "p" + juce::String (static_cast<int> (i));
        if (usedParamIds.count (p.id) > 0)
            p.id << "_" << juce::String (static_cast<int> (i));
        usedParamIds.insert (p.id);

        if (p.name.trim().isEmpty())
            p.name = p.id;

        if (p.slot < 0 || p.slot >= kMaxAutomatableSlots || usedSlots.count (p.slot) > 0)
        {
            int nextSlot = 0;
            while (usedSlots.count (nextSlot) > 0 && nextSlot < kMaxAutomatableSlots)
                ++nextSlot;
            p.slot = nextSlot;
        }
        usedSlots.insert (p.slot);

        p.type = p.type.toLowerCase().trim();
        if (p.type != "float" && p.type != "bool" && p.type != "choice")
            p.type = "float";

        if (p.type == "bool")
        {
            p.minValue = 0.0f;
            p.maxValue = 1.0f;
            p.skew = 1.0f;
        }
        else if (p.type == "choice")
        {
            if (p.choices.isEmpty())
                p.choices = juce::StringArray { "Option 1", "Option 2" };
            p.minValue = 0.0f;
            p.maxValue = static_cast<float> (p.choices.size() - 1);
            p.skew = 1.0f;
        }

        if (! std::isfinite (p.minValue)) p.minValue = 0.0f;
        if (! std::isfinite (p.maxValue)) p.maxValue = 1.0f;
        if (p.maxValue <= p.minValue)
            p.maxValue = p.minValue + 1.0f;
        if (! std::isfinite (p.defaultValue))
            p.defaultValue = p.minValue;
        p.defaultValue = juce::jlimit (p.minValue, p.maxValue, p.defaultValue);
        if (! std::isfinite (p.skew) || p.skew <= 0.05f || p.skew > 10.0f)
            p.skew = 1.0f;
    }

    // Validate DSP nodes
    spec.dsp.polyphony = juce::jlimit (1, 16, spec.dsp.polyphony);
    spec.dsp.glideMs = juce::jlimit (0.0f, 2000.0f, spec.dsp.glideMs);

    const auto& validTypes = getSupportedNodeTypes();
    std::set<juce::String> nodeIds;

    auto validateNodeList = [&] (std::vector<DspNodeSpec>& nodes, const juce::String& listName)
    {
        for (size_t i = 0; i < nodes.size(); ++i)
        {
            auto& n = nodes[i];
            if (n.id.trim().isEmpty())
                n.id = listName + "_" + juce::String (static_cast<int> (i));
            nodeIds.insert (n.id);

            if (validTypes.count (n.type) == 0)
            {
                res.ok = false;
                res.errors.add ("Unsupported DSP node type '" + n.type + "' in node '" + n.id + "'.");
            }

            for (const auto& [pname, binding] : n.params)
            {
                if (binding.isBoundToParam && usedParamIds.count (binding.paramId) == 0)
                {
                    res.ok = false;
                    res.errors.add ("Node '" + n.id + "' param '" + pname + "' references unknown parameter '" + binding.paramId + "'.");
                }
            }
        }
    };

    validateNodeList (spec.dsp.voiceNodes, "voice");
    validateNodeList (spec.dsp.fxNodes, "fx");

    if (spec.dsp.voiceNodes.empty() && spec.dsp.fxNodes.empty())
    {
        res.ok = false;
        res.errors.add ("DSP graph is empty: specify at least one node in 'fxNodes' or 'voiceNodes'.");
    }

    for (const auto& m : spec.dsp.modulations)
    {
        if (m.targetNode.isNotEmpty() && nodeIds.count (m.targetNode) == 0)
            res.warnings.add ("Modulation targets unknown node '" + m.targetNode + "'.");
        if (m.amountParamId.isNotEmpty() && usedParamIds.count (m.amountParamId) == 0)
            res.warnings.add ("Modulation amountParam references unknown parameter '" + m.amountParamId + "'.");
    }

    // Auto-generate UI if AI omitted sections
    if (spec.ui.sections.empty() && ! spec.parameters.empty())
    {
        UiSectionSpec autoSec;
        autoSec.title = "Controls";
        autoSec.columns = juce::jlimit (2, 4, static_cast<int> (spec.parameters.size()));
        for (const auto& p : spec.parameters)
        {
            UiWidgetSpec w;
            w.paramId = p.id;
            w.label = p.name;
            if (p.type == "bool") w.type = "toggle";
            else if (p.type == "choice") w.type = "selector";
            else w.type = "knob";
            autoSec.widgets.push_back (w);
        }
        spec.ui.sections.push_back (autoSec);
    }
    else
    {
        for (auto& sec : spec.ui.sections)
        {
            sec.columns = juce::jlimit (1, 6, sec.columns);
            for (auto& w : sec.widgets)
            {
                w.type = w.type.toLowerCase().trim();
                if (w.paramId.isNotEmpty() && usedParamIds.count (w.paramId) == 0)
                    res.warnings.add ("UI widget '" + w.label + "' references unknown parameter '" + w.paramId + "'.");
                if (w.label.isEmpty() && w.paramId.isNotEmpty())
                    if (const auto* p = spec.findParamById (w.paramId))
                        w.label = p->name;
            }
        }
    }

    return res;
}

bool parsePluginSpecFromVar (const juce::var& root, PluginSpec& outSpec, ValidationResult& outValidation)
{
    auto* obj = root.getDynamicObject();
    if (obj == nullptr)
    {
        outValidation.ok = false;
        outValidation.errors.add ("Root JSON value is not an object.");
        return false;
    }

    PluginSpec spec;
    if (obj->hasProperty ("schemaVersion"))
        spec.schemaVersion = static_cast<int> (obj->getProperty ("schemaVersion"));
    if (obj->hasProperty ("name"))
        spec.name = obj->getProperty ("name").toString();
    if (obj->hasProperty ("subtitle"))
        spec.subtitle = obj->getProperty ("subtitle").toString();
    if (obj->hasProperty ("description"))
        spec.description = obj->getProperty ("description").toString();
    if (obj->hasProperty ("mode"))
        spec.mode = obj->getProperty ("mode").toString();
    if (obj->hasProperty ("themeId"))
        spec.themeId = obj->getProperty ("themeId").toString();
    if (obj->hasProperty ("localManual"))
        spec.localManual = obj->getProperty ("localManual").toString();

    if (auto* pArr = obj->getProperty ("parameters").getArray())
    {
        int autoSlot = 0;
        for (const auto& pv : *pArr)
        {
            if (auto* pObj = pv.getDynamicObject())
            {
                ParamDef p;
                p.slot = pObj->hasProperty ("slot") ? static_cast<int> (pObj->getProperty ("slot")) : autoSlot;
                ++autoSlot;
                p.id = pObj->getProperty ("id").toString();
                p.name = pObj->getProperty ("name").toString();
                p.unit = pObj->getProperty ("unit").toString();
                if (pObj->hasProperty ("type"))
                    p.type = pObj->getProperty ("type").toString();
                if (pObj->hasProperty ("min"))
                    p.minValue = static_cast<float> (pObj->getProperty ("min"));
                if (pObj->hasProperty ("max"))
                    p.maxValue = static_cast<float> (pObj->getProperty ("max"));
                if (pObj->hasProperty ("default"))
                    p.defaultValue = static_cast<float> (pObj->getProperty ("default"));
                else
                    p.defaultValue = 0.5f * (p.minValue + p.maxValue);
                if (pObj->hasProperty ("skew"))
                    p.skew = static_cast<float> (pObj->getProperty ("skew"));
                if (auto* cArr = pObj->getProperty ("choices").getArray())
                    for (const auto& c : *cArr)
                        p.choices.add (c.toString());
                spec.parameters.push_back (p);
            }
        }
    }

    if (auto* dspObj = obj->getProperty ("dsp").getDynamicObject())
    {
        if (dspObj->hasProperty ("polyphony"))
            spec.dsp.polyphony = static_cast<int> (dspObj->getProperty ("polyphony"));
        if (dspObj->hasProperty ("glideMs"))
            spec.dsp.glideMs = static_cast<float> (dspObj->getProperty ("glideMs"));
        if (dspObj->hasProperty ("monoLegato"))
            spec.dsp.monoLegato = static_cast<bool> (dspObj->getProperty ("monoLegato"));
        if (auto* vArr = dspObj->getProperty ("voiceNodes").getArray())
            for (const auto& nv : *vArr)
                spec.dsp.voiceNodes.push_back (parseNode (nv));
        if (auto* fArr = dspObj->getProperty ("fxNodes").getArray())
            for (const auto& nv : *fArr)
                spec.dsp.fxNodes.push_back (parseNode (nv));
        // Backwards/shortcut compatibility: accept top-level "nodes" as fxNodes
        if (spec.dsp.fxNodes.empty())
            if (auto* nArr = dspObj->getProperty ("nodes").getArray())
                for (const auto& nv : *nArr)
                    spec.dsp.fxNodes.push_back (parseNode (nv));

        if (auto* mArr = dspObj->getProperty ("modulations").getArray())
        {
            for (const auto& mv : *mArr)
            {
                if (auto* mObj = mv.getDynamicObject())
                {
                    ModRouteSpec m;
                    m.source = mObj->getProperty ("source").toString();
                    m.targetNode = mObj->getProperty ("targetNode").toString();
                    m.targetParam = mObj->getProperty ("targetParam").toString();
                    m.amount = static_cast<float> (mObj->getProperty ("amount"));
                    if (mObj->hasProperty ("amountParam"))
                        m.amountParamId = mObj->getProperty ("amountParam").toString();
                    if (mObj->hasProperty ("bipolar"))
                        m.bipolar = static_cast<bool> (mObj->getProperty ("bipolar"));
                    spec.dsp.modulations.push_back (m);
                }
            }
        }
    }

    if (auto* uiObj = obj->getProperty ("ui").getDynamicObject())
    {
        if (uiObj->hasProperty ("showOscilloscope"))
            spec.ui.showOscilloscope = static_cast<bool> (uiObj->getProperty ("showOscilloscope"));
        if (uiObj->hasProperty ("showSpectrum"))
            spec.ui.showSpectrum = static_cast<bool> (uiObj->getProperty ("showSpectrum"));
        if (auto* sArr = uiObj->getProperty ("sections").getArray())
        {
            for (const auto& sv : *sArr)
            {
                if (auto* sObj = sv.getDynamicObject())
                {
                    UiSectionSpec sec;
                    sec.title = sObj->getProperty ("title").toString();
                    if (sObj->hasProperty ("columns"))
                        sec.columns = static_cast<int> (sObj->getProperty ("columns"));
                    if (sObj->hasProperty ("accentHex"))
                        sec.accentHex = sObj->getProperty ("accentHex").toString();
                    if (auto* wArr = sObj->getProperty ("widgets").getArray())
                    {
                        for (const auto& wv : *wArr)
                        {
                            if (auto* wObj = wv.getDynamicObject())
                            {
                                UiWidgetSpec w;
                                if (wObj->hasProperty ("type"))
                                    w.type = wObj->getProperty ("type").toString();
                                w.paramId = wObj->getProperty ("param").toString();
                                if (w.paramId.isEmpty() && wObj->hasProperty ("paramId"))
                                    w.paramId = wObj->getProperty ("paramId").toString();
                                w.paramIdY = wObj->getProperty ("paramY").toString();
                                if (w.paramIdY.isEmpty() && wObj->hasProperty ("paramIdY"))
                                    w.paramIdY = wObj->getProperty ("paramIdY").toString();
                                w.label = wObj->getProperty ("label").toString();
                                if (wObj->hasProperty ("size"))
                                    w.size = wObj->getProperty ("size").toString();
                                if (wObj->hasProperty ("colSpan"))
                                    w.colSpan = juce::jlimit (1, 4, static_cast<int> (wObj->getProperty ("colSpan")));
                                sec.widgets.push_back (w);
                            }
                        }
                    }
                    spec.ui.sections.push_back (sec);
                }
            }
        }
    }

    if (auto* chatArr = obj->getProperty ("chatHistory").getArray())
    {
        for (const auto& cv : *chatArr)
        {
            if (auto* cObj = cv.getDynamicObject())
            {
                ChatMessage msg;
                msg.role = cObj->getProperty ("role").toString();
                msg.text = cObj->getProperty ("text").toString();
                msg.timestamp = cObj->getProperty ("timestamp").toString();
                msg.patchName = cObj->getProperty ("patchName").toString();
                spec.chatHistory.push_back (msg);
            }
        }
    }

    outValidation = validatePluginSpec (spec);
    if (outValidation.ok)
        outSpec = std::move (spec);
    return outValidation.ok;
}

juce::String extractJsonObjectFromText (const juce::String& rawText)
{
    auto trimmed = rawText.trim();
    if (trimmed.isEmpty())
        return {};

    // Strip markdown ```json ... ``` fences if present
    const int fenceStart = trimmed.indexOf ("```");
    if (fenceStart >= 0)
    {
        int contentStart = trimmed.indexOf (fenceStart + 3, "\n");
        if (contentStart >= 0)
        {
            int fenceEnd = trimmed.lastIndexOf ("```");
            if (fenceEnd > contentStart)
                trimmed = trimmed.substring (contentStart + 1, fenceEnd).trim();
        }
    }

    // Balanced brace scan for first top-level JSON object
    int start = trimmed.indexOfChar ('{');
    if (start < 0)
        return {};

    int depth = 0;
    bool inString = false;
    bool escaped = false;
    for (int i = start; i < trimmed.length(); ++i)
    {
        const auto ch = trimmed[i];
        if (escaped)
        {
            escaped = false;
            continue;
        }
        if (ch == '\\' && inString)
        {
            escaped = true;
            continue;
        }
        if (ch == '"')
        {
            inString = ! inString;
            continue;
        }
        if (! inString)
        {
            if (ch == '{')
                ++depth;
            else if (ch == '}')
            {
                --depth;
                if (depth == 0)
                    return trimmed.substring (start, i + 1);
            }
        }
    }
    return trimmed.substring (start);
}

bool parsePluginSpecFromJson (const juce::String& jsonText, PluginSpec& outSpec, ValidationResult& outValidation)
{
    const auto extracted = extractJsonObjectFromText (jsonText);
    if (extracted.isEmpty())
    {
        outValidation.ok = false;
        outValidation.errors.add ("No JSON object found in text.");
        return false;
    }

    juce::var parsed;
    auto err = juce::JSON::parse (extracted, parsed);
    if (err.failed())
    {
        outValidation.ok = false;
        outValidation.errors.add ("JSON syntax error: " + err.getErrorMessage());
        return false;
    }

    return parsePluginSpecFromVar (parsed, outSpec, outValidation);
}

} // namespace vvst
