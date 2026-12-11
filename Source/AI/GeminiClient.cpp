#include "GeminiClient.h"
#include "../Common/ThemePresets.h"
#include <juce_events/juce_events.h>

#if JUCE_WINDOWS
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #include <winhttp.h>
#endif

namespace vvst
{

juce::String GeminiClient::buildSystemInstruction (const GlobalConfig& globalConfig,
                                                   const PluginSpec& currentSpec,
                                                   bool isSynthTarget)
{
    juce::String sys;
    sys << "You are VVST Architect, an elite audio DSP engineer and VST3 plugin UI designer embedded inside FL Studio.\n"
        << "Your job is to generate or iteratively modify a complete, working real-time VST3 audio plugin from the user's chat messages.\n\n"
        << "TARGET HOST MODE: " << (isSynthTarget ? "MIDI Synthesizer / Instrument (VVST Synth - prioritize voiceNodes + fxNodes, mode='synth' or 'hybrid')"
                                                  : "Audio Effect / Insert Processor (VVST FX - prioritize fxNodes, mode='effect' or 'hybrid')") << "\n\n"
        << "OUTPUT FORMAT (STRICT JSON ONLY):\n"
        << "Return ONLY a single valid JSON object with this exact top-level structure:\n"
        << "{\n"
        << "  \"assistantMessage\": \"Concise friendly explanation of what you built or changed (1-3 sentences)\",\n"
        << "  \"plugin\": {\n"
        << "    \"schemaVersion\": 1,\n"
        << "    \"name\": \"Short Plugin Name\",\n"
        << "    \"subtitle\": \"Short subtitle describing topology\",\n"
        << "    \"description\": \"Technical summary\",\n"
        << "    \"mode\": \"effect\" | \"synth\" | \"hybrid\",\n"
        << "    \"themeId\": \"studio_dark\" | \"vintage_analog\" | \"cyberpunk_neon\" | \"minimal_braun\" | \"retro_crt\" | \"glass_aurora\",\n"
        << "    \"parameters\": [\n"
        << "      { \"slot\": 0, \"id\": \"drive\", \"name\": \"Drive\", \"unit\": \"dB\", \"type\": \"float\"|\"bool\"|\"choice\", \"min\": 0.0, \"max\": 24.0, \"default\": 6.0, \"skew\": 0.7, \"choices\": [] }\n"
        << "    ],\n"
        << "    \"dsp\": {\n"
        << "      \"polyphony\": 8, \"glideMs\": 0.0, \"monoLegato\": false,\n"
        << "      \"voiceNodes\": [ ... ],\n"
        << "      \"fxNodes\": [ ... ],\n"
        << "      \"modulations\": [ { \"source\": \"lfo1\", \"targetNode\": \"filt\", \"targetParam\": \"cutoff\", \"amount\": 1.0, \"amountParam\": \"mod_depth\", \"bipolar\": true } ]\n"
        << "    },\n"
        << "    \"ui\": {\n"
        << "      \"showOscilloscope\": true,\n"
        << "      \"showSpectrum\": true,\n"
        << "      \"sections\": [\n"
        << "        { \"title\": \"SECTION\", \"columns\": 3, \"widgets\": [ { \"type\": \"knob\"|\"hslider\"|\"vslider\"|\"toggle\"|\"selector\"|\"xypad\", \"param\": \"drive\", \"paramY\": \"\", \"label\": \"Drive\", \"size\": \"sm\"|\"md\"|\"lg\" } ] }\n"
        << "      ]\n"
        << "    }\n"
        << "  }\n"
        << "}\n\n"
        << "CRITICAL FL STUDIO AUTOMATION RULES:\n"
        << "- Every user control MUST reference a parameter in 'parameters' with a unique 'slot' (0..63).\n"
        << "- When modifying an existing plugin, PRESERVE existing parameter slot indices and ids whenever possible so FL Studio automation clips stay intact!\n"
        << "- Bind node params to automatable parameters using: { \"param\": \"<paramId>\", \"scale\": 1.0, \"offset\": 0.0 }.\n"
        << "- Use 'skew': 0.3 for frequency Hz knobs, 0.45 for ms time knobs, 1.0 for linear.\n\n"
        << "SUPPORTED DSP NODE TYPES & PARAMS:\n"
        << "1. osc: wave('sine'|'saw'|'square'|'triangle'|'pulse'|'supersaw'|'fm'), waveSelect, detuneCents, octave, semi, level, pw, fmRatio, fmIndex, freq\n"
        << "2. noise: color('white'|'pink'|'vinyl'), level\n"
        << "3. adsr: attackMs, decayMs, sustain(0..1), releaseMs (use inside voiceNodes!)\n"
        << "4. lfo: wave('sine'|'saw'|'square'|'triangle'|'sample_hold'), rate(Hz), syncDiv(beats)\n"
        << "5. env_follower: attackMs, releaseMs\n"
        << "6. svf: mode('lp'|'hp'|'bp'|'notch'|'peak'), cutoff(Hz), resonance(0..0.95)\n"
        << "7. biquad: mode('lp'|'hp'|'bp'|'notch'|'peak'|'lowshelf'|'highshelf'|'allpass'), freq(Hz), q, gainDb\n"
        << "8. comb: freq(Hz), feedback(-0.95..0.95)\n"
        << "9. formant: vowel(0..1 morphs A-E-I-O-U), resonance(0.3..0.94)\n"
        << "10. saturator: mode('soft'|'tube'|'tape'|'hard'|'fold'|'rectify'), drive(dB 0..36), asymmetry(-0.5..0.5)\n"
        << "11. bitcrush: bits(1.5..24), downsample(1..64)\n"
        << "12. waveshaper: drive(dB), fold(0..1), harm2(0..1), harm3(0..1)\n"
        << "13. delay: timeMs(1..4000), syncDiv, feedback(0..0.94), damping(Hz), pingPong(0|1), mix(0..1)\n"
        << "14. chorus: rate(Hz), depth(0..1), feedback(-0.8..0.8), mix(0..1)\n"
        << "15. phaser: rate(Hz), depth(0..1), feedback(-0.9..0.9), mix(0..1)\n"
        << "16. reverb: size(0.05..1), damping(0..0.95), shimmer(0..1), freeze(0|1), mix(0..1)\n"
        << "17. granular: grainMs(15..500), reverse(0|1), freeze(0|1), stutter(0|1), mix(0..1)\n"
        << "18. compressor: thresholdDb(-60..0), ratio(1..20), attackMs, releaseMs, makeupDb\n"
        << "19. gate: thresholdDb(-80..0), attackMs, releaseMs\n"
        << "20. stereo: width(0..2.5), pan(-1..1), bassMonoHz(0..300), haasMs(0..25)\n"
        << "21. gain: gainDb(-48..24)\n"
        << "22. ringmod: freq(Hz), mix(0..1)\n"
        << "Modulation sources: any lfo/adsr/env_follower node id, or 'velocity', 'modwheel', 'note'.\n"
        << "Modulation targetParam: 'cutoff', 'res', 'timeMs', 'drive', 'gainDb', 'pan', 'pitch', 'level', 'vowel'.\n"
        << "Available themeId presets: studio_dark, vintage_analog, cyberpunk_neon, minimal_braun, retro_crt, glass_aurora.\n\n";

    // Inject BOTH Global Default Manual AND Per-Instance Local Manual
    const auto combinedManuals = GlobalConfig::combineManuals (globalConfig.defaultGlobalManual, currentSpec.localManual);
    if (combinedManuals.isNotEmpty())
    {
        sys << "USER BEHAVIOR MANUALS (MUST FOLLOW STRICTLY):\n"
            << combinedManuals << "\n";
    }

    return sys;
}

bool GeminiClient::parseAiReplyJson (const juce::String& rawText,
                                     const PluginSpec& baseSpec,
                                     PluginSpec& outSpec,
                                     juce::String& outAssistantMsg,
                                     ValidationResult& outValidation)
{
    const auto extracted = extractJsonObjectFromText (rawText);
    if (extracted.isEmpty())
    {
        outValidation.ok = false;
        outValidation.errors.add ("Model response did not contain a valid JSON object.");
        return false;
    }

    juce::var root;
    auto err = juce::JSON::parse (extracted, root);
    if (err.failed())
    {
        outValidation.ok = false;
        outValidation.errors.add ("Invalid JSON from Gemini: " + err.getErrorMessage());
        return false;
    }

    auto* obj = root.getDynamicObject();
    if (obj == nullptr)
    {
        outValidation.ok = false;
        outValidation.errors.add ("JSON root is not an object.");
        return false;
    }

    juce::var pluginVar = root;
    if (obj->hasProperty ("assistantMessage"))
        outAssistantMsg = obj->getProperty ("assistantMessage").toString().trim();
    if (obj->hasProperty ("plugin"))
        pluginVar = obj->getProperty ("plugin");

    if (! parsePluginSpecFromVar (pluginVar, outSpec, outValidation))
        return false;

    // Preserve localManual & chatHistory from base instance unless explicitly supplied
    if (outSpec.localManual.isEmpty())
        outSpec.localManual = baseSpec.localManual;
    outSpec.chatHistory = baseSpec.chatHistory;

    if (outAssistantMsg.isEmpty())
        outAssistantMsg = "Updated plugin to \"" + outSpec.name + "\" (" + juce::String (static_cast<int> (outSpec.parameters.size())) + " automatable controls).";

    return true;
}

static bool performHttpPostJsonJuceUrl (const juce::String& model,
                                        const juce::String& apiKey,
                                        const juce::String& requestBodyUtf8,
                                        juce::String& outResponseBody,
                                        juce::String& outError,
                                        const std::atomic<bool>& cancelFlag)
{
    const juce::String endpoint = "https://generativelanguage.googleapis.com/v1beta/models/"
                                + model.trim() + ":generateContent";
    juce::URL url (endpoint);
    url = url.withPOSTData (requestBodyUtf8);

    int statusCode = 0;
    const juce::String extraHeaders = "Content-Type: application/json\r\n"
                                      "x-goog-api-key: " + apiKey.trim() + "\r\n";

    auto options = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inPostData)
                       .withExtraHeaders (extraHeaders)
                       .withConnectionTimeoutMs (90000)
                       .withStatusCode (&statusCode)
                       .withHttpRequestCmd ("POST");

    auto stream = url.createInputStream (options);
    if (stream == nullptr)
    {
        outError = "Could not connect to generativelanguage.googleapis.com (HTTPS stream failed). Check internet connection.";
        return false;
    }

    juce::MemoryBlock mem;
    char chunk[4096];
    while (! stream->isExhausted())
    {
        if (cancelFlag.load (std::memory_order_relaxed))
        {
            outError = "Request cancelled.";
            return false;
        }
        const int n = stream->read (chunk, sizeof (chunk));
        if (n <= 0)
            break;
        mem.append (chunk, static_cast<size_t> (n));
    }

    outResponseBody = mem.toString();

    if (statusCode < 200 || statusCode >= 300)
    {
        juce::var errJson;
        if (juce::JSON::parse (outResponseBody, errJson).wasOk())
        {
            if (auto* eObj = errJson.getDynamicObject())
                if (auto* inner = eObj->getProperty ("error").getDynamicObject())
                    outError = "Gemini API (" + juce::String (statusCode) + "): "
                             + inner->getProperty ("message").toString();
        }
        if (outError.isEmpty())
            outError = "Gemini HTTP error " + juce::String (statusCode) + ".";
        return false;
    }

    return true;
}

bool GeminiClient::performHttpPostJson (const juce::String& model,
                                        const juce::String& apiKey,
                                        const juce::String& requestBodyUtf8,
                                        juce::String& outResponseBody,
                                        juce::String& outError,
                                        const std::atomic<bool>& cancelFlag)
{
#if JUCE_WINDOWS
    juce::ignoreUnused (&performHttpPostJsonJuceUrl);
    HINTERNET hSession = WinHttpOpen (L"VVST-Plugin/1.0",
                                      WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                      WINHTTP_NO_PROXY_NAME,
                                      WINHTTP_NO_PROXY_BYPASS, 0);
    if (! hSession)
    {
        outError = "WinHttpOpen failed (code " + juce::String (static_cast<int> (GetLastError())) + ").";
        return false;
    }

    // 10s connect, 90s receive timeout for larger reasoning models
    WinHttpSetTimeouts (hSession, 10000, 10000, 30000, 90000);

    HINTERNET hConnect = WinHttpConnect (hSession, L"generativelanguage.googleapis.com",
                                         INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (! hConnect)
    {
        outError = "Could not connect to generativelanguage.googleapis.com (code " + juce::String (static_cast<int> (GetLastError())) + ").";
        WinHttpCloseHandle (hSession);
        return false;
    }

    const juce::String pathStr = "/v1beta/models/" + model.trim() + ":generateContent";
    const std::wstring wPath = pathStr.toWideCharPointer();

    HINTERNET hRequest = WinHttpOpenRequest (hConnect, L"POST", wPath.c_str(),
                                             nullptr, WINHTTP_NO_REFERER,
                                             WINHTTP_DEFAULT_ACCEPT_TYPES,
                                             WINHTTP_FLAG_SECURE);
    if (! hRequest)
    {
        outError = "WinHttpOpenRequest failed (code " + juce::String (static_cast<int> (GetLastError())) + ").";
        WinHttpCloseHandle (hConnect);
        WinHttpCloseHandle (hSession);
        return false;
    }

    const juce::String headers = "Content-Type: application/json\r\nx-goog-api-key: " + apiKey.trim() + "\r\n";
    const std::wstring wHeaders = headers.toWideCharPointer();

    const auto utf8 = requestBodyUtf8.toStdString();
    BOOL ok = WinHttpSendRequest (hRequest,
                                  wHeaders.c_str(),
                                  static_cast<DWORD> (wHeaders.size()),
                                  const_cast<char*> (utf8.data()),
                                  static_cast<DWORD> (utf8.size()),
                                  static_cast<DWORD> (utf8.size()),
                                  0);
    if (! ok)
    {
        outError = "HTTPS send failed (code " + juce::String (static_cast<int> (GetLastError())) + "). Check internet connection.";
        WinHttpCloseHandle (hRequest);
        WinHttpCloseHandle (hConnect);
        WinHttpCloseHandle (hSession);
        return false;
    }

    ok = WinHttpReceiveResponse (hRequest, nullptr);
    if (! ok)
    {
        outError = "HTTPS receive failed (code " + juce::String (static_cast<int> (GetLastError())) + ").";
        WinHttpCloseHandle (hRequest);
        WinHttpCloseHandle (hConnect);
        WinHttpCloseHandle (hSession);
        return false;
    }

    DWORD statusCode = 0;
    DWORD statusSize = sizeof (statusCode);
    WinHttpQueryHeaders (hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                         WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusSize, WINHTTP_NO_HEADER_INDEX);

    std::string responseBytes;
    while (! cancelFlag.load (std::memory_order_relaxed))
    {
        DWORD avail = 0;
        if (! WinHttpQueryDataAvailable (hRequest, &avail) || avail == 0)
            break;

        std::string chunk (avail, '\0');
        DWORD readCount = 0;
        if (WinHttpReadData (hRequest, chunk.data(), avail, &readCount) && readCount > 0)
            responseBytes.append (chunk.data(), readCount);
        else
            break;
    }

    WinHttpCloseHandle (hRequest);
    WinHttpCloseHandle (hConnect);
    WinHttpCloseHandle (hSession);

    if (cancelFlag.load (std::memory_order_relaxed))
    {
        outError = "Request cancelled.";
        return false;
    }

    outResponseBody = juce::String::fromUTF8 (responseBytes.data(), static_cast<int> (responseBytes.size()));

    if (statusCode < 200 || statusCode >= 300)
    {
        // Extract Google API error message if present
        juce::var errJson;
        if (juce::JSON::parse (outResponseBody, errJson).wasOk())
        {
            if (auto* eObj = errJson.getDynamicObject())
                if (auto* inner = eObj->getProperty ("error").getDynamicObject())
                    outError = "Gemini API (" + juce::String (static_cast<int> (statusCode)) + "): "
                             + inner->getProperty ("message").toString();
        }
        if (outError.isEmpty())
            outError = "Gemini HTTP error " + juce::String (static_cast<int> (statusCode)) + ".";
        return false;
    }

    return true;
#else
    return performHttpPostJsonJuceUrl (model, apiKey, requestBodyUtf8, outResponseBody, outError, cancelFlag);
#endif
}

class GeminiClient::WorkerThread final : public juce::Thread
{
public:
    WorkerThread (GeminiClient& ownerRef,
                  GeminiRequest reqIn,
                  std::function<void (const juce::String&)> statusCb,
                  std::function<void (const GeminiResponse&)> completeCb)
        : juce::Thread ("VVST_GeminiWorker"),
          owner (ownerRef),
          req (std::move (reqIn)),
          onStatus (std::move (statusCb)),
          onComplete (std::move (completeCb))
    {
    }

    void run() override
    {
        GeminiResponse finalResp;
        const auto apiKey = req.globalConfig.getEffectiveApiKey();
        if (apiKey.isEmpty())
        {
            finalResp.success = false;
            finalResp.errorMessage = "Missing Gemini API key. Open Settings (gear icon) and enter your Gemini API key, or set GEMINI_API_KEY.";
            deliver (finalResp);
            return;
        }

        const auto sysInstruction = GeminiClient::buildSystemInstruction (req.globalConfig, req.currentSpec, req.isSynthTarget);
        const auto currentPluginJson = pluginSpecToJson (req.currentSpec, false, false);

        // Build conversation contents array
        juce::Array<juce::var> contents;

        // Include up to last 6 messages of history for iterative vibe-coding continuity
        const int histCount = static_cast<int> (req.currentSpec.chatHistory.size());
        const int histStart = std::max (0, histCount - 6);
        for (int i = histStart; i < histCount; ++i)
        {
            const auto& m = req.currentSpec.chatHistory[static_cast<size_t> (i)];
            if (m.role != "user" && m.role != "assistant")
                continue;
            auto* cObj = new juce::DynamicObject();
            cObj->setProperty ("role", m.role == "assistant" ? "model" : "user");
            juce::Array<juce::var> parts;
            auto* pObj = new juce::DynamicObject();
            pObj->setProperty ("text", m.text);
            parts.add (juce::var (pObj));
            cObj->setProperty ("parts", parts);
            contents.add (juce::var (cObj));
        }

        // Current user prompt + live plugin JSON snapshot
        auto makeUserTurn = [] (const juce::String& text)
        {
            auto* cObj = new juce::DynamicObject();
            cObj->setProperty ("role", "user");
            juce::Array<juce::var> parts;
            auto* pObj = new juce::DynamicObject();
            pObj->setProperty ("text", text);
            parts.add (juce::var (pObj));
            cObj->setProperty ("parts", parts);
            return juce::var (cObj);
        };

        auto makeModelTurn = [] (const juce::String& text)
        {
            auto* cObj = new juce::DynamicObject();
            cObj->setProperty ("role", "model");
            juce::Array<juce::var> parts;
            auto* pObj = new juce::DynamicObject();
            pObj->setProperty ("text", text);
            parts.add (juce::var (pObj));
            cObj->setProperty ("parts", parts);
            return juce::var (cObj);
        };

        juce::String promptPayload;
        promptPayload << "CURRENT PLUGIN JSON:\n" << currentPluginJson << "\n\n"
                      << "USER REQUEST:\n" << req.userPrompt;
        contents.add (makeUserTurn (promptPayload));

        const int maxAttempts = 1 + juce::jlimit (0, 3, req.globalConfig.maxSelfHealRetries);

        for (int attempt = 1; attempt <= maxAttempts; ++attempt)
        {
            if (threadShouldExit() || owner.cancelRequested.load (std::memory_order_relaxed))
            {
                finalResp.success = false;
                finalResp.errorMessage = "Cancelled.";
                deliver (finalResp);
                return;
            }

            finalResp.attemptsUsed = attempt;
            postStatus (attempt == 1
                        ? ("Generating plugin with " + req.globalConfig.geminiModel + "...")
                        : ("Self-healing validation error (attempt " + juce::String (attempt) + "/" + juce::String (maxAttempts) + ")..."));

            // Build Gemini generateContent JSON request
            auto* body = new juce::DynamicObject();
            {
                auto* sysObj = new juce::DynamicObject();
                juce::Array<juce::var> sysParts;
                auto* sp = new juce::DynamicObject();
                sp->setProperty ("text", sysInstruction);
                sysParts.add (juce::var (sp));
                sysObj->setProperty ("parts", sysParts);
                body->setProperty ("system_instruction", juce::var (sysObj));
            }
            body->setProperty ("contents", contents);
            {
                auto* genCfg = new juce::DynamicObject();
                genCfg->setProperty ("temperature", 0.45);
                genCfg->setProperty ("responseMimeType", "application/json");
                body->setProperty ("generationConfig", juce::var (genCfg));
            }

            const auto reqJson = juce::JSON::toString (juce::var (body), true);
            juce::String respBody, httpErr;
            if (! GeminiClient::performHttpPostJson (req.globalConfig.geminiModel, apiKey, reqJson,
                                                     respBody, httpErr, owner.cancelRequested))
            {
                finalResp.success = false;
                finalResp.errorMessage = httpErr;
                deliver (finalResp);
                return;
            }

            // Extract candidates[0].content.parts[0].text
            juce::var parsedResp;
            if (juce::JSON::parse (respBody, parsedResp).failed())
            {
                finalResp.success = false;
                finalResp.errorMessage = "Could not parse Gemini HTTP JSON envelope.";
                deliver (finalResp);
                return;
            }

            juce::String modelText;
            if (auto* rObj = parsedResp.getDynamicObject())
                if (auto* cands = rObj->getProperty ("candidates").getArray())
                    if (! cands->isEmpty())
                        if (auto* c0 = (*cands)[0].getDynamicObject())
                            if (auto* content = c0->getProperty ("content").getDynamicObject())
                                if (auto* parts = content->getProperty ("parts").getArray())
                                    for (const auto& pt : *parts)
                                        if (auto* ptObj = pt.getDynamicObject())
                                            modelText << ptObj->getProperty ("text").toString();

            if (modelText.trim().isEmpty())
            {
                finalResp.success = false;
                finalResp.errorMessage = "Gemini returned an empty response.";
                deliver (finalResp);
                return;
            }

            PluginSpec candidateSpec;
            juce::String assistantMsg;
            ValidationResult val;
            if (GeminiClient::parseAiReplyJson (modelText, req.currentSpec, candidateSpec, assistantMsg, val))
            {
                finalResp.success = true;
                finalResp.hasUpdatedSpec = true;
                finalResp.updatedSpec = std::move (candidateSpec);
                finalResp.assistantMessage = assistantMsg;
                deliver (finalResp);
                return;
            }

            // Self-heal loop: feed validation errors back to Gemini
            if (attempt < maxAttempts)
            {
                contents.add (makeModelTurn (modelText));
                contents.add (makeUserTurn ("Your JSON failed validation with these errors:\n"
                                            + val.toSummary()
                                            + "\nPlease fix ONLY the issues and return the complete valid JSON object."));
            }
            else
            {
                finalResp.success = false;
                finalResp.errorMessage = "Validation failed after " + juce::String (attempt) + " attempts:\n" + val.toSummary();
                deliver (finalResp);
                return;
            }
        }
    }

private:
    void postStatus (const juce::String& status)
    {
        if (onStatus)
        {
            auto cb = onStatus;
            juce::MessageManager::callAsync ([cb, status] { cb (status); });
        }
    }

    void deliver (const GeminiResponse& resp)
    {
        owner.busy.store (false, std::memory_order_relaxed);
        if (onComplete)
        {
            auto cb = onComplete;
            juce::MessageManager::callAsync ([cb, resp] { cb (resp); });
        }
    }

    GeminiClient& owner;
    GeminiRequest req;
    std::function<void (const juce::String&)> onStatus;
    std::function<void (const GeminiResponse&)> onComplete;
};

GeminiClient::GeminiClient() = default;
GeminiClient::~GeminiClient()
{
    cancelPending();
}

void GeminiClient::cancelPending()
{
    cancelRequested.store (true, std::memory_order_relaxed);
    if (worker)
    {
        worker->stopThread (3000);
        worker.reset();
    }
    busy.store (false, std::memory_order_relaxed);
}

void GeminiClient::sendPromptAsync (const GeminiRequest& req,
                                    std::function<void (const juce::String& status)> onStatus,
                                    std::function<void (const GeminiResponse& response)> onComplete)
{
    cancelPending();
    cancelRequested.store (false, std::memory_order_relaxed);
    busy.store (true, std::memory_order_relaxed);
    worker = std::make_unique<WorkerThread> (*this, req, std::move (onStatus), std::move (onComplete));
    worker->startThread();
}

} // namespace vvst
