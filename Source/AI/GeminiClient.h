#pragma once

#include "../Common/PluginSpec.h"
#include "../Common/GlobalConfig.h"
#include <juce_core/juce_core.h>
#include <atomic>
#include <functional>
#include <memory>

namespace vvst
{

struct GeminiRequest
{
    juce::String userPrompt;
    PluginSpec currentSpec;
    GlobalConfig globalConfig;
    bool isSynthTarget = false;
};

struct GeminiResponse
{
    bool success = false;
    juce::String errorMessage;
    juce::String assistantMessage;
    PluginSpec updatedSpec;
    bool hasUpdatedSpec = false;
    int attemptsUsed = 1;
};

class GeminiClient
{
public:
    GeminiClient();
    ~GeminiClient();

    // Builds the full system instruction combining schema reference + Global Manual + Local Manual
    static juce::String buildSystemInstruction (const GlobalConfig& globalConfig,
                                                const PluginSpec& currentSpec,
                                                bool isSynthTarget);

    // Parses a raw Gemini response text containing either {assistantMessage, plugin} or a raw PluginSpec
    static bool parseAiReplyJson (const juce::String& rawText,
                                  const PluginSpec& baseSpec,
                                  PluginSpec& outSpec,
                                  juce::String& outAssistantMsg,
                                  ValidationResult& outValidation);

    // Asynchronous request (runs on background thread, invokes callback on JUCE Message Thread)
    void sendPromptAsync (const GeminiRequest& req,
                          std::function<void (const juce::String& status)> onStatus,
                          std::function<void (const GeminiResponse& response)> onComplete);

    void cancelPending();
    bool isBusy() const noexcept { return busy.load (std::memory_order_relaxed); }

private:
    static bool performHttpPostJson (const juce::String& model,
                                     const juce::String& apiKey,
                                     const juce::String& requestBodyUtf8,
                                     juce::String& outResponseBody,
                                     juce::String& outError,
                                     const std::atomic<bool>& cancelFlag);

    class WorkerThread;
    std::unique_ptr<WorkerThread> worker;
    std::atomic<bool> busy { false };
    std::atomic<bool> cancelRequested { false };
};

} // namespace vvst
