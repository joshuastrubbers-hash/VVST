#include "StarterPresets.h"

namespace vvst
{

const std::vector<StarterPresetEntry>& getStarterPresets()
{
    static const std::vector<StarterPresetEntry> presets = {
        // 1. Cassette Tape Warmth (FX - Vintage Analog)
        {
            "cassette_warmth",
            "Cassette Tape Warmth",
            "Effect",
            R"JSON({
  "schemaVersion": 1,
  "name": "Cassette Tape Warmth",
  "subtitle": "Analog Tape Saturation, Wow/Flutter & Warm Tone",
  "description": "Lush lo-fi analog cassette machine with tape drive, pitch wobble via modulated delay, warm lowpass roll-off, and subtle vinyl crackle.",
  "mode": "effect",
  "themeId": "vintage_analog",
  "parameters": [
    { "slot": 0, "id": "drive", "name": "Tape Drive", "unit": "dB", "type": "float", "min": 0.0, "max": 24.0, "default": 7.5, "skew": 0.7 },
    { "slot": 1, "id": "tone", "name": "Tone Cutoff", "unit": "Hz", "type": "float", "min": 600.0, "max": 18000.0, "default": 7500.0, "skew": 0.35 },
    { "slot": 2, "id": "wow_depth", "name": "Wow Depth", "unit": "ms", "type": "float", "min": 0.0, "max": 8.0, "default": 1.8, "skew": 0.7 },
    { "slot": 3, "id": "wow_rate", "name": "Wow Rate", "unit": "Hz", "type": "float", "min": 0.1, "max": 6.0, "default": 0.85, "skew": 0.5 },
    { "slot": 4, "id": "crackle", "name": "Hiss / Dust", "unit": "%", "type": "float", "min": 0.0, "max": 100.0, "default": 12.0, "skew": 0.6 },
    { "slot": 5, "id": "width", "name": "Stereo Width", "unit": "%", "type": "float", "min": 0.0, "max": 200.0, "default": 110.0, "skew": 1.0 }
  ],
  "dsp": {
    "fxNodes": [
      { "id": "lfo_wow", "type": "lfo", "params": { "wave": "sine", "rate": { "param": "wow_rate" } } },
      { "id": "sat", "type": "saturator", "params": { "mode": "tape", "drive": { "param": "drive" }, "asymmetry": 0.15 } },
      { "id": "wobble", "type": "delay", "params": { "timeMs": 12.0, "feedback": 0.0, "damping": 14000.0, "mix": 1.0 } },
      { "id": "tone_filt", "type": "svf", "params": { "mode": "lp", "cutoff": { "param": "tone" }, "resonance": 0.18 } },
      { "id": "dust", "type": "noise", "params": { "color": "vinyl", "level": { "param": "crackle", "scale": 0.0007 } }, "mix": 1.0 },
      { "id": "widener", "type": "stereo", "params": { "width": { "param": "width", "scale": 0.01 } } }
    ],
    "modulations": [
      { "source": "lfo_wow", "targetNode": "wobble", "targetParam": "timeMs", "amount": 1.0, "amountParam": "wow_depth", "bipolar": true }
    ]
  },
  "ui": {
    "showOscilloscope": true,
    "showSpectrum": true,
    "sections": [
      {
        "title": "TAPE STAGE",
        "columns": 2,
        "widgets": [
          { "type": "knob", "param": "drive", "label": "Drive", "size": "lg" },
          { "type": "knob", "param": "tone", "label": "Tone", "size": "lg" }
        ]
      },
      {
        "title": "TRANSPORT & CHARACTER",
        "columns": 4,
        "widgets": [
          { "type": "knob", "param": "wow_depth", "label": "Wow Depth", "size": "md" },
          { "type": "knob", "param": "wow_rate", "label": "Wow Rate", "size": "md" },
          { "type": "knob", "param": "crackle", "label": "Tape Hiss", "size": "md" },
          { "type": "knob", "param": "width", "label": "Width", "size": "md" }
        ]
      }
    ]
  }
})JSON"
        },

        // 2. Shimmer Space Reverb (FX - Aurora Glass)
        {
            "shimmer_space",
            "Shimmer Space Reverb",
            "Effect",
            R"JSON({
  "schemaVersion": 1,
  "name": "Shimmer Space",
  "subtitle": "Lush Modulated Shimmer Reverb & Stereo Chorus",
  "description": "Expansive atmospheric reverb with octave shimmer feedback, lush stereo chorus pre-stage, freeze switch, and high-cut damping.",
  "mode": "effect",
  "themeId": "glass_aurora",
  "parameters": [
    { "slot": 0, "id": "size", "name": "Room Size", "unit": "%", "type": "float", "min": 10.0, "max": 100.0, "default": 78.0, "skew": 1.0 },
    { "slot": 1, "id": "shimmer", "name": "Shimmer", "unit": "%", "type": "float", "min": 0.0, "max": 100.0, "default": 42.0, "skew": 1.0 },
    { "slot": 2, "id": "damping", "name": "Damping", "unit": "%", "type": "float", "min": 0.0, "max": 100.0, "default": 35.0, "skew": 1.0 },
    { "slot": 3, "id": "chorus_mix", "name": "Ensemble", "unit": "%", "type": "float", "min": 0.0, "max": 100.0, "default": 30.0, "skew": 1.0 },
    { "slot": 4, "id": "rev_mix", "name": "Reverb Mix", "unit": "%", "type": "float", "min": 0.0, "max": 100.0, "default": 48.0, "skew": 1.0 },
    { "slot": 5, "id": "freeze", "name": "Freeze", "unit": "", "type": "bool", "min": 0.0, "max": 1.0, "default": 0.0, "skew": 1.0 }
  ],
  "dsp": {
    "fxNodes": [
      { "id": "ens", "type": "chorus", "params": { "rate": 0.65, "depth": 0.45, "mix": { "param": "chorus_mix", "scale": 0.01 } } },
      { "id": "space", "type": "reverb", "params": { "size": { "param": "size", "scale": 0.01 }, "damping": { "param": "damping", "scale": 0.01 }, "shimmer": { "param": "shimmer", "scale": 0.01 }, "freeze": { "param": "freeze" }, "width": 1.0, "mix": { "param": "rev_mix", "scale": 0.01 } } }
    ]
  },
  "ui": {
    "showOscilloscope": true,
    "showSpectrum": true,
    "sections": [
      {
        "title": "SPACE ENGINE",
        "columns": 3,
        "widgets": [
          { "type": "knob", "param": "size", "label": "Size", "size": "lg" },
          { "type": "knob", "param": "shimmer", "label": "Shimmer", "size": "lg" },
          { "type": "knob", "param": "rev_mix", "label": "Mix", "size": "lg" }
        ]
      },
      {
        "title": "COLOR & MOTION",
        "columns": 3,
        "widgets": [
          { "type": "knob", "param": "damping", "label": "Damping", "size": "md" },
          { "type": "knob", "param": "chorus_mix", "label": "Ensemble", "size": "md" },
          { "type": "toggle", "param": "freeze", "label": "Freeze Tail", "size": "md" }
        ]
      }
    ]
  }
})JSON"
        },

        // 3. Cyber Acid Filter & Delay (FX - Cyberpunk Neon)
        {
            "cyber_acid_fx",
            "Cyber Acid Filter",
            "Effect",
            R"JSON({
  "schemaVersion": 1,
  "name": "Cyber Acid Filter",
  "subtitle": "Resonant ZDF Filter, Envelope Auto-Wah & Ping-Pong Delay",
  "description": "Aggressive resonant filter with XY pad control, dynamic envelope follower sweep, wavefold grit, and ping-pong stereo delay.",
  "mode": "effect",
  "themeId": "cyberpunk_neon",
  "parameters": [
    { "slot": 0, "id": "cutoff", "name": "Cutoff", "unit": "Hz", "type": "float", "min": 40.0, "max": 16000.0, "default": 1400.0, "skew": 0.3 },
    { "slot": 1, "id": "res", "name": "Resonance", "unit": "%", "type": "float", "min": 0.0, "max": 95.0, "default": 58.0, "skew": 1.0 },
    { "slot": 2, "id": "env_amt", "name": "Env Follow", "unit": "Hz", "type": "float", "min": 0.0, "max": 6000.0, "default": 2200.0, "skew": 0.5 },
    { "slot": 3, "id": "grit", "name": "Fold Grit", "unit": "dB", "type": "float", "min": 0.0, "max": 18.0, "default": 5.0, "skew": 0.8 },
    { "slot": 4, "id": "delay_ms", "name": "Delay Time", "unit": "ms", "type": "float", "min": 40.0, "max": 850.0, "default": 250.0, "skew": 0.5 },
    { "slot": 5, "id": "delay_fb", "name": "Feedback", "unit": "%", "type": "float", "min": 0.0, "max": 88.0, "default": 42.0, "skew": 1.0 },
    { "slot": 6, "id": "delay_mix", "name": "Delay Mix", "unit": "%", "type": "float", "min": 0.0, "max": 100.0, "default": 28.0, "skew": 1.0 }
  ],
  "dsp": {
    "fxNodes": [
      { "id": "envf", "type": "env_follower", "params": { "attackMs": 8.0, "releaseMs": 140.0 } },
      { "id": "filt", "type": "svf", "params": { "mode": "lp", "cutoff": { "param": "cutoff" }, "resonance": { "param": "res", "scale": 0.01 } } },
      { "id": "drive", "type": "saturator", "params": { "mode": "fold", "drive": { "param": "grit" } } },
      { "id": "pp", "type": "delay", "params": { "pingPong": 1.0, "timeMs": { "param": "delay_ms" }, "feedback": { "param": "delay_fb", "scale": 0.01 }, "damping": 6500.0, "mix": { "param": "delay_mix", "scale": 0.01 } } }
    ],
    "modulations": [
      { "source": "envf", "targetNode": "filt", "targetParam": "cutoff", "amount": 1.0, "amountParam": "env_amt", "bipolar": false }
    ]
  },
  "ui": {
    "showOscilloscope": true,
    "showSpectrum": true,
    "sections": [
      {
        "title": "FILTER XY MATRIX",
        "columns": 2,
        "widgets": [
          { "type": "xypad", "param": "cutoff", "paramY": "res", "label": "Cutoff / Resonance", "size": "lg" },
          { "type": "knob", "param": "env_amt", "label": "Env Sweep", "size": "md" }
        ]
      },
      {
        "title": "GRIT & PING-PONG",
        "columns": 4,
        "widgets": [
          { "type": "knob", "param": "grit", "label": "Fold Grit", "size": "md" },
          { "type": "knob", "param": "delay_ms", "label": "Delay ms", "size": "md" },
          { "type": "knob", "param": "delay_fb", "label": "Feedback", "size": "md" },
          { "type": "knob", "param": "delay_mix", "label": "Delay Mix", "size": "md" }
        ]
      }
    ]
  }
})JSON"
        },

        // 4. Studio Bus Punch & Glue (FX - Studio Slate)
        {
            "studio_bus_punch",
            "Studio Bus Punch",
            "Effect",
            R"JSON({
  "schemaVersion": 1,
  "name": "Studio Bus Punch",
  "subtitle": "Modern Bus Compressor, Harmonic Exciter & Tight Bass Mono",
  "description": "Clean mastering-grade bus compressor with gentle tube warmth, crisp high shelf air, and mono sub-bass anchoring.",
  "mode": "effect",
  "themeId": "studio_dark",
  "parameters": [
    { "slot": 0, "id": "thresh", "name": "Threshold", "unit": "dB", "type": "float", "min": -36.0, "max": 0.0, "default": -14.0, "skew": 1.0 },
    { "slot": 1, "id": "ratio", "name": "Ratio", "unit": ":1", "type": "float", "min": 1.2, "max": 12.0, "default": 3.5, "skew": 0.6 },
    { "slot": 2, "id": "attack", "name": "Attack", "unit": "ms", "type": "float", "min": 1.0, "max": 80.0, "default": 12.0, "skew": 0.5 },
    { "slot": 3, "id": "release", "name": "Release", "unit": "ms", "type": "float", "min": 20.0, "max": 600.0, "default": 140.0, "skew": 0.5 },
    { "slot": 4, "id": "makeup", "name": "Makeup", "unit": "dB", "type": "float", "min": 0.0, "max": 18.0, "default": 3.0, "skew": 1.0 },
    { "slot": 5, "id": "air", "name": "Air Shelf", "unit": "dB", "type": "float", "min": -6.0, "max": 9.0, "default": 1.8, "skew": 1.0 },
    { "slot": 6, "id": "warmth", "name": "Tube Glue", "unit": "dB", "type": "float", "min": 0.0, "max": 12.0, "default": 2.5, "skew": 1.0 }
  ],
  "dsp": {
    "fxNodes": [
      { "id": "comp", "type": "compressor", "params": { "thresholdDb": { "param": "thresh" }, "ratio": { "param": "ratio" }, "attackMs": { "param": "attack" }, "releaseMs": { "param": "release" }, "makeupDb": { "param": "makeup" } } },
      { "id": "tube", "type": "saturator", "params": { "mode": "tube", "drive": { "param": "warmth" } } },
      { "id": "air_eq", "type": "biquad", "params": { "mode": "highshelf", "freq": 8500.0, "q": 0.7, "gainDb": { "param": "air" } } },
      { "id": "stereo_tidy", "type": "stereo", "params": { "width": 1.05, "bassMonoHz": 120.0 } }
    ]
  },
  "ui": {
    "showOscilloscope": true,
    "showSpectrum": true,
    "sections": [
      {
        "title": "DYNAMICS",
        "columns": 5,
        "widgets": [
          { "type": "knob", "param": "thresh", "label": "Threshold", "size": "lg" },
          { "type": "knob", "param": "ratio", "label": "Ratio", "size": "md" },
          { "type": "knob", "param": "attack", "label": "Attack", "size": "md" },
          { "type": "knob", "param": "release", "label": "Release", "size": "md" },
          { "type": "knob", "param": "makeup", "label": "Makeup", "size": "lg" }
        ]
      },
      {
        "title": "TONE & HARMONICS",
        "columns": 2,
        "widgets": [
          { "type": "hslider", "param": "warmth", "label": "Tube Glue", "size": "md" },
          { "type": "hslider", "param": "air", "label": "Air Shelf 8.5k", "size": "md" }
        ]
      }
    ]
  }
})JSON"
        },

        // 5. Neon Supersaw Poly Synth (Synth - Studio Dark / Cyberpunk)
        {
            "neon_supersaw_synth",
            "Neon Supersaw Synth",
            "Synth",
            R"JSON({
  "schemaVersion": 1,
  "name": "Neon Supersaw",
  "subtitle": "Polyphonic Supersaw Synth with Filter Envelope, Chorus & Space",
  "description": "Lush 8-voice polyphonic supersaw synthesizer with detuned unison, resonant lowpass filter envelope, stereo chorus, and airy reverb.",
  "mode": "synth",
  "themeId": "cyberpunk_neon",
  "parameters": [
    { "slot": 0, "id": "detune", "name": "Detune", "unit": "ct", "type": "float", "min": 0.0, "max": 60.0, "default": 18.0, "skew": 0.7 },
    { "slot": 1, "id": "cutoff", "name": "Filter Cutoff", "unit": "Hz", "type": "float", "min": 60.0, "max": 18000.0, "default": 2400.0, "skew": 0.3 },
    { "slot": 2, "id": "res", "name": "Resonance", "unit": "%", "type": "float", "min": 0.0, "max": 90.0, "default": 28.0, "skew": 1.0 },
    { "slot": 3, "id": "env_depth", "name": "Filter Env", "unit": "Hz", "type": "float", "min": 0.0, "max": 10000.0, "default": 3600.0, "skew": 0.45 },
    { "slot": 4, "id": "attack", "name": "Attack", "unit": "ms", "type": "float", "min": 1.0, "max": 1500.0, "default": 18.0, "skew": 0.35 },
    { "slot": 5, "id": "decay", "name": "Decay", "unit": "ms", "type": "float", "min": 15.0, "max": 2500.0, "default": 420.0, "skew": 0.4 },
    { "slot": 6, "id": "sustain", "name": "Sustain", "unit": "%", "type": "float", "min": 0.0, "max": 100.0, "default": 62.0, "skew": 1.0 },
    { "slot": 7, "id": "release", "name": "Release", "unit": "ms", "type": "float", "min": 10.0, "max": 3500.0, "default": 520.0, "skew": 0.4 },
    { "slot": 8, "id": "chorus", "name": "Chorus", "unit": "%", "type": "float", "min": 0.0, "max": 100.0, "default": 35.0, "skew": 1.0 },
    { "slot": 9, "id": "reverb", "name": "Reverb", "unit": "%", "type": "float", "min": 0.0, "max": 100.0, "default": 26.0, "skew": 1.0 }
  ],
  "dsp": {
    "polyphony": 8,
    "glideMs": 15.0,
    "voiceNodes": [
      { "id": "osc1", "type": "osc", "params": { "wave": "supersaw", "detuneCents": { "param": "detune" }, "level": 0.7 } },
      { "id": "vfilt", "type": "svf", "params": { "mode": "lp", "cutoff": { "param": "cutoff" }, "resonance": { "param": "res", "scale": 0.01 } } },
      { "id": "amp_env", "type": "adsr", "params": { "attackMs": { "param": "attack" }, "decayMs": { "param": "decay" }, "sustain": { "param": "sustain", "scale": 0.01 }, "releaseMs": { "param": "release" } } }
    ],
    "fxNodes": [
      { "id": "ch", "type": "chorus", "params": { "rate": 0.55, "depth": 0.5, "mix": { "param": "chorus", "scale": 0.01 } } },
      { "id": "rev", "type": "reverb", "params": { "size": 0.74, "damping": 0.35, "shimmer": 0.15, "mix": { "param": "reverb", "scale": 0.01 } } }
    ],
    "modulations": [
      { "source": "amp_env", "targetNode": "vfilt", "targetParam": "cutoff", "amount": 1.0, "amountParam": "env_depth", "bipolar": false }
    ]
  },
  "ui": {
    "showOscilloscope": true,
    "showSpectrum": true,
    "sections": [
      {
        "title": "OSCILLATOR & FILTER",
        "columns": 4,
        "widgets": [
          { "type": "knob", "param": "detune", "label": "Detune", "size": "lg" },
          { "type": "knob", "param": "cutoff", "label": "Cutoff", "size": "lg" },
          { "type": "knob", "param": "res", "label": "Resonance", "size": "md" },
          { "type": "knob", "param": "env_depth", "label": "Env Depth", "size": "md" }
        ]
      },
      {
        "title": "ENVELOPE & SPACE",
        "columns": 6,
        "widgets": [
          { "type": "vslider", "param": "attack", "label": "A", "size": "md" },
          { "type": "vslider", "param": "decay", "label": "D", "size": "md" },
          { "type": "vslider", "param": "sustain", "label": "S", "size": "md" },
          { "type": "vslider", "param": "release", "label": "R", "size": "md" },
          { "type": "knob", "param": "chorus", "label": "Chorus", "size": "md" },
          { "type": "knob", "param": "reverb", "label": "Reverb", "size": "md" }
        ]
      }
    ]
  }
})JSON"
        },

        // 6. Braun Minimal Acid Bass (Synth - Minimal Braun)
        {
            "braun_acid_bass",
            "Braun Acid 303",
            "Synth",
            R"JSON({
  "schemaVersion": 1,
  "name": "Braun Acid 303",
  "subtitle": "Monophonic Squelchy Acid Bassline Synthesizer",
  "description": "Punchy mono acid bass synth with glide, sharp filter decay, resonant squelch, and analog overdrive.",
  "mode": "synth",
  "themeId": "minimal_braun",
  "parameters": [
    { "slot": 0, "id": "wave", "name": "Waveform", "unit": "", "type": "choice", "min": 0.0, "max": 1.0, "default": 0.0, "choices": ["Saw", "Square"] },
    { "slot": 1, "id": "cutoff", "name": "Cutoff", "unit": "Hz", "type": "float", "min": 50.0, "max": 9000.0, "default": 480.0, "skew": 0.3 },
    { "slot": 2, "id": "res", "name": "Resonance", "unit": "%", "type": "float", "min": 0.0, "max": 94.0, "default": 72.0, "skew": 1.0 },
    { "slot": 3, "id": "env_mod", "name": "Env Mod", "unit": "Hz", "type": "float", "min": 0.0, "max": 9000.0, "default": 4200.0, "skew": 0.4 },
    { "slot": 4, "id": "decay", "name": "Decay", "unit": "ms", "type": "float", "min": 25.0, "max": 1400.0, "default": 240.0, "skew": 0.45 },
    { "slot": 5, "id": "drive", "name": "Overdrive", "unit": "dB", "type": "float", "min": 0.0, "max": 24.0, "default": 10.0, "skew": 0.7 }
  ],
  "dsp": {
    "polyphony": 1,
    "glideMs": 45.0,
    "monoLegato": true,
    "voiceNodes": [
      { "id": "osc1", "type": "osc", "params": { "wave": "saw", "waveSelect": { "param": "wave" }, "level": 0.85 } },
      { "id": "vfilt", "type": "svf", "params": { "mode": "lp", "cutoff": { "param": "cutoff" }, "resonance": { "param": "res", "scale": 0.01 } } },
      { "id": "amp_env", "type": "adsr", "params": { "attackMs": 2.0, "decayMs": { "param": "decay" }, "sustain": 0.25, "releaseMs": 90.0 } }
    ],
    "fxNodes": [
      { "id": "sat", "type": "saturator", "params": { "mode": "hard", "drive": { "param": "drive" } } }
    ],
    "modulations": [
      { "source": "amp_env", "targetNode": "vfilt", "targetParam": "cutoff", "amount": 1.0, "amountParam": "env_mod", "bipolar": false }
    ]
  },
  "ui": {
    "showOscilloscope": true,
    "showSpectrum": true,
    "sections": [
      {
        "title": "ACID VOICE",
        "columns": 3,
        "widgets": [
          { "type": "selector", "param": "wave", "label": "Wave", "size": "md" },
          { "type": "knob", "param": "cutoff", "label": "Cutoff", "size": "lg" },
          { "type": "knob", "param": "res", "label": "Resonance", "size": "lg" }
        ]
      },
      {
        "title": "MODULATION & DRIVE",
        "columns": 3,
        "widgets": [
          { "type": "knob", "param": "env_mod", "label": "Env Mod", "size": "md" },
          { "type": "knob", "param": "decay", "label": "Decay", "size": "md" },
          { "type": "knob", "param": "drive", "label": "Overdrive", "size": "md" }
        ]
      }
    ]
  }
})JSON"
        }
    };
    return presets;
}

PluginSpec getStarterSpecById (const juce::String& id, bool isSynthFallback)
{
    const auto& all = getStarterPresets();
    for (const auto& entry : all)
    {
        if (entry.id == id)
        {
            PluginSpec spec;
            ValidationResult val;
            if (parsePluginSpecFromJson (entry.jsonSpec, spec, val))
                return spec;
        }
    }
    return getDefaultStarterSpec (isSynthFallback);
}

PluginSpec getDefaultStarterSpec (bool isSynth)
{
    const auto& all = getStarterPresets();
    const juce::String targetId = isSynth ? "neon_supersaw_synth" : "cassette_warmth";
    for (const auto& entry : all)
    {
        if (entry.id == targetId)
        {
            PluginSpec spec;
            ValidationResult val;
            if (parsePluginSpecFromJson (entry.jsonSpec, spec, val))
                return spec;
        }
    }

    // Minimal safe fallback
    PluginSpec fallback;
    fallback.name = isSynth ? "VVST Synth Init" : "VVST FX Init";
    fallback.mode = isSynth ? "synth" : "effect";
    DspNodeSpec g;
    g.id = "gain1";
    g.type = "gain";
    g.params["gainDb"].constantValue = 0.0f;
    fallback.dsp.fxNodes.push_back (g);
    return fallback;
}

} // namespace vvst
