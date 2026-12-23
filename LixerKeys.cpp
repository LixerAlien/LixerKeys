#include <juce_audio_utils/juce_audio_utils.h>

using APVTS = juce::AudioProcessorValueTreeState;
static const juce::StringArray sounds { "Konpa Guitar", "Synth Brass", "Konpa Lead", "Warm Pad", "E-Piano", "Round Bass", "Cowbell", "Tanbou", "808 Bass", "Log Drum", "Sample" };

struct Sample { juce::AudioBuffer<float> data; double rate = 44100.0; };
struct AnyNote : juce::SynthesiserSound
{
    bool appliesToNote (int) override { return true; }
    bool appliesToChannel (int) override { return true; }
};

struct Voice : juce::SynthesiserVoice
{
    APVTS& state;
    Sample& sample;
    juce::ADSR env;
    int type = 0;
    double p1 = 0, p2 = 0, pos = 0, step = 0, ratio = 1, age = 0;
    float level = 0, low = 0, prev = 0;
    float wire[8192] {};
    int write = 0;
    juce::Random noise;

    Voice (APVTS& s, Sample& sm) : state (s), sample (sm) {}
    float get (const char* id) const { return state.getRawParameterValue (id)->load(); }
    bool canPlaySound (juce::SynthesiserSound*) override { return true; }

    void startNote (int note, float velocity, juce::SynthesiserSound*, int) override
    {
        type = (int) get ("sound");
        step = juce::MidiMessage::getMidiNoteInHertz (note) / getSampleRate();
        ratio = std::pow (2.0, (note - get ("root")) / 12.0) * sample.rate / getSampleRate();
        p1 = p2 = pos = age = 0;
        low = prev = 0;
        write = 0;
        for (auto& w : wire) w = 0;
        const int period = juce::jlimit (2, 8190, (int) (1.0 / step));
        for (int i = 8192 - period - 1; i < 8192; ++i) wire[i] = noise.nextFloat() * 2.0f - 1.0f;
        level = velocity * 0.3f;
        const float a = get ("attack"), r = get ("release");
        juce::ADSR::Parameters e { a, 0.2f, 0.8f, r };
        if (type == 0) e = { 0.001f, 1.2f, 0.0f, juce::jmin (r, 0.15f) };
        if (type == 1) e = { a + 0.02f, 0.25f, 0.7f, r };
        if (type == 3) e.attack = a + 0.3f;
        if (type == 4) e = { 0.003f, 2.0f, 0.0f, r };
        if (type == 6) e = { 0.001f, 0.25f, 0.0f, 0.1f };
        if (type == 7) e = { 0.001f, 0.35f, 0.0f, 0.15f };
        if (type == 8) e = { 0.002f, 2.5f, 0.0f, r };
        if (type == 9) e = { 0.001f, 0.45f, 0.0f, r };
        env.setSampleRate (getSampleRate());
        env.setParameters (e);
        env.reset();
        env.noteOn();
    }

    void stopNote (float, bool tail) override
    {
        if (tail) env.noteOff();
        else { env.reset(); clearCurrentNote(); }
    }
    void pitchWheelMoved (int) override {}
    void controllerMoved (int, int) override {}

    // PolyBLEP saw: much less aliasing than a plain ramp
    static float saw (double p, double dt)
    {
        double v = 2.0 * p - 1.0;
        if (p < dt)            { const double t = p / dt;         v -= t + t - t * t - 1.0; }
        else if (p > 1.0 - dt) { const double t = (p - 1.0) / dt; v -= t * t + t + t + 1.0; }
        return (float) v;
    }

    void renderNextBlock (juce::AudioBuffer<float>& out, int start, int num) override
    {
        if (! isVoiceActive()) return;
        const float tone = get ("tone");
        const double twoPi = juce::MathConstants<double>::twoPi;
        for (int i = start; i < start + num; ++i)
        {
            const double t = age / getSampleRate();
            double drop = 1.0;
            if (type == 7) drop = 1.0 + 0.6 * std::exp (-t * 45.0);
            if (type == 8) drop = 1.0 + 2.0 * std::exp (-t * 40.0);
            if (type == 9) drop = 1.0 + 1.2 * std::exp (-t * 60.0);
            const float s1 = (float) std::sin (twoPi * p1);
            float x = 0;
            double cutoff = 150.0 * std::pow (100.0, (double) tone);
            if (type == 0) // plucked string
            {
                double read = write - (1.0 / step - 0.5);
                while (read < 0) read += 8192.0;
                const int n = (int) read;
                const float f = (float) (read - n);
                const float y = wire[n & 8191] * (1.0f - f) + wire[(n + 1) & 8191] * f;
                wire[write] = (0.99f + 0.008f * tone) * 0.5f * (y + prev);
                prev = y;
                write = (write + 1) & 8191;
                x = y * 1.4f;
            }
            if (type == 1 || type == 3)
                x = 0.5f * (saw (p1, step) + saw (p2, step * 1.006));
            if (type == 1)
                cutoff *= 0.25 + 0.75 * (1.0 - std::exp (-t * 30.0));
            if (type == 2)
                x = 0.4f * saw (p1, step) + (p2 < 0.5 ? 0.3f : -0.3f);
            if (type == 4)
                x = (float) std::sin (twoPi * p1 + (0.3 + 2.0 * tone * std::exp (-t * 3.0)) * s1);
            if (type == 5)
                x = 0.8f * s1 + 0.4f * saw (p1, step);
            if (type == 6)
                x = 0.35f * ((p1 < 0.5 ? 1.0f : -1.0f) + (p2 < 0.5 ? 1.0f : -1.0f));
            if (type == 7)
                x = s1 + (noise.nextFloat() - 0.5f) * (float) (tone * std::exp (-t * 90.0));
            if (type == 8)
                x = std::tanh ((1.0f + 3.0f * tone) * s1);
            if (type == 9)
                x = s1 + (float) (tone * 0.6 * std::exp (-t * 12.0) * std::sin (2.0 * twoPi * p1));
            if (type == 10)
            {
                const int n = (int) pos, length = sample.data.getNumSamples();
                if (n + 1 >= length) { clearCurrentNote(); return; }
                const float f = (float) (pos - n);
                x = sample.data.getSample (0, n) * (1.0f - f) + sample.data.getSample (0, n + 1) * f;
                pos += ratio;
            }
            if ((type >= 1 && type <= 3) || type == 5)
            {
                if (type == 5) cutoff *= 0.15;
                low += (float) (1.0 - std::exp (-twoPi * juce::jmin (cutoff, 16000.0) / getSampleRate())) * (x - low);
                x = low;
            }
            x *= level * env.getNextSample();
            for (int c = 0; c < out.getNumChannels(); ++c)
                out.addSample (c, i, x);
            if (type == 2 && t > 0.25) drop = 1.0 + 0.006 * std::sin (twoPi * 5.5 * t);
            p1 += step * drop;          p1 -= std::floor (p1);
            p2 += step * (type == 6 ? 1.48 : 1.006) * drop;  p2 -= std::floor (p2);
            age += 1.0;
            if (! env.isActive()) { clearCurrentNote(); return; }
        }
    }
};

struct LixerKeys : juce::AudioProcessor
{
    APVTS state { *this, nullptr, "LixerKeys", layout() };
    Sample sample;
    juce::Synthesiser synth;
    juce::Reverb reverb;
    juce::MidiKeyboardState keyboard;

    static APVTS::ParameterLayout layout()
    {
        APVTS::ParameterLayout l;
        l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "sound", 1 }, "Sound", sounds, 0));
        auto knob = [&l] (const char* id, const char* name, float lo, float hi, float step, float start)
        {
            l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name,
                   juce::NormalisableRange<float> (lo, hi, step), start));
        };
        knob ("tone", "Tone", 0, 1, 0.01f, 0.6f);
        knob ("attack", "Attack s", 0.001f, 2, 0.001f, 0.005f);
        knob ("release", "Release s", 0.01f, 4, 0.01f, 0.3f);
        knob ("reverb", "Reverb", 0, 1, 0.01f, 0.2f);
        knob ("volume", "Volume dB", -30, 6, 0.1f, -6);
        knob ("root", "Sample Root Note", 24, 96, 1, 60);
        return l;
    }

    LixerKeys() : AudioProcessor (BusesProperties().withOutput ("Out", juce::AudioChannelSet::stereo()))
    {
        for (int i = 0; i < 16; ++i) synth.addVoice (new Voice (state, sample));
        synth.addSound (new AnyNote());
    }

    bool isBusesLayoutSupported (const BusesLayout& b) const override
    {
        return b.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
    }

    // Reads up to 30 seconds of the file's first channel
    void load (const juce::File& file)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
        if (reader == nullptr) return;
        const int length = (int) juce::jmin (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 30));
        juce::AudioBuffer<float> data (1, length);
        reader->read (&data, 0, length, 0, true, false);
        const juce::ScopedLock lock (getCallbackLock());
        synth.allNotesOff (0, false);
        sample.data = std::move (data);
        sample.rate = reader->sampleRate;
        state.state.setProperty ("sample", file.getFullPathName(), nullptr);
    }

    void prepareToPlay (double sr, int) override
    {
        synth.setCurrentPlaybackSampleRate (sr);
        reverb.setSampleRate (sr);
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        juce::ScopedNoDenormals noDenormals;
        buffer.clear();
        keyboard.processNextMidiBuffer (midi, 0, buffer.getNumSamples(), true);
        synth.renderNextBlock (buffer, midi, 0, buffer.getNumSamples());
        const float wet = state.getRawParameterValue ("reverb")->load();
        juce::Reverb::Parameters r;
        r.roomSize = 0.7f;
        r.wetLevel = wet * 0.4f;
        r.dryLevel = 0.5f;
        reverb.setParameters (r);
        reverb.processStereo (buffer.getWritePointer (0), buffer.getWritePointer (1), buffer.getNumSamples());
        buffer.applyGain (juce::Decibels::decibelsToGain (state.getRawParameterValue ("volume")->load()));
    }

    void releaseResources() override {}
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "LIXER KEYS"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 5.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& data) override
    {
        if (auto xml = state.copyState().createXml())
            copyXmlToBinary (*xml, data);
    }
    void setStateInformation (const void* data, int size) override
    {
        if (auto xml = getXmlFromBinary (data, size))
        {
            state.replaceState (juce::ValueTree::fromXml (*xml));
            const juce::String path = state.state.getProperty ("sample").toString();
            if (juce::File::isAbsolutePath (path)) load (juce::File (path));
        }
    }
};

struct Editor : juce::AudioProcessorEditor
{
    LixerKeys& keys;
    juce::MidiKeyboardComponent piano;
    juce::ComboBox picker;
    juce::TextButton button { "Load WAV sample" };
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<APVTS::ComboBoxAttachment> pickerLink;
    juce::OwnedArray<juce::Slider> knobs;
    juce::OwnedArray<juce::Label> names;
    juce::OwnedArray<APVTS::SliderAttachment> links;

    Editor (LixerKeys& p) : AudioProcessorEditor (p), keys (p),
        piano (p.keyboard, juce::MidiKeyboardComponent::horizontalKeyboard)
    {
        addAndMakeVisible (piano);
        picker.addItemList (sounds, 1);
        pickerLink = std::make_unique<APVTS::ComboBoxAttachment> (p.state, "sound", picker);
        addAndMakeVisible (picker);
        addAndMakeVisible (button);
        button.onClick = [this]
        {
            chooser = std::make_unique<juce::FileChooser> ("Choose a sample", juce::File(), "*.wav");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                [this] (const juce::FileChooser& fc)
                {
                    if (fc.getResult().existsAsFile())
                    {
                        keys.load (fc.getResult());
                        picker.setSelectedId (11);
                    }
                });
        };
        for (auto* id : { "tone", "attack", "release", "reverb", "volume", "root" })
        {
            auto* k = knobs.add (new juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow));
            links.add (new APVTS::SliderAttachment (p.state, id, *k));
            auto* n = names.add (new juce::Label ({}, p.state.getParameter (id)->getName (30)));
            n->setJustificationType (juce::Justification::centred);
            addAndMakeVisible (k);
            addAndMakeVisible (n);
        }
        setSize (660, 350);
    }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff0d1b2a));
        g.setColour (juce::Colours::white);
        g.setFont (28.0f);
        g.drawText ("LIXER KEYS", 0, 8, getWidth(), 34, juce::Justification::centred);
    }
    void resized() override
    {
        piano.setBounds (10, 250, 640, 90);
        picker.setBounds (130, 55, 190, 28);
        button.setBounds (340, 55, 190, 28);
        for (int i = 0; i < knobs.size(); ++i)
        {
            names[i]->setBounds (i * 110, 105, 110, 20);
            knobs[i]->setBounds (i * 110, 128, 110, 110);
        }
    }
};

juce::AudioProcessorEditor* LixerKeys::createEditor() { return new Editor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LixerKeys(); }
