/*
  ==============================================================================

   This file is part of the JUCE tutorials.
   Copyright (c) 2020 - Raw Material Software Limited

   The code included in this file is provided under the terms of the ISC license
   http://www.isc.org/downloads/software-support-policy/isc-license. Permission
   To use, copy, modify, and/or distribute this software for any purpose with or
   without fee is hereby granted provided that the above copyright notice and
   this permission notice appear in all copies.

   THE SOFTWARE IS PROVIDED "AS IS" WITHOUT ANY WARRANTY, AND ALL WARRANTIES,
   WHETHER EXPRESSED OR IMPLIED, INCLUDING MERCHANTABILITY AND FITNESS FOR
   PURPOSE, ARE DISCLAIMED.

  ==============================================================================
*/

/*******************************************************************************
 The block below describes the properties of this PIP. A PIP is a short snippet
 of code that can be read by the Projucer and used to generate a JUCE project.

 BEGIN_JUCE_PIP_METADATA

 name:             SynthUsingMidiInputTutorial
 version:          2.0.0
 vendor:           JUCE
 website:          http://juce.com
 description:      Synthesiser with midi input.

 dependencies:     juce_audio_basics, juce_audio_devices, juce_audio_formats,
                   juce_audio_processors, juce_audio_utils, juce_core,
                   juce_data_structures, juce_events, juce_graphics,
                   juce_gui_basics, juce_gui_extra
 exporters:        xcode_mac, vs2019, linux_make

 type:             Component
 mainClass:        MainContentComponent

 useLocalCopy:     1

 END_JUCE_PIP_METADATA

*******************************************************************************/


#pragma once

//==============================================================================
/** AudioSource that drives a JUCE Synthesiser loaded with the pianoC4.wav sample. */
class SynthAudioSource   : public juce::AudioSource
{
public:
    SynthAudioSource (juce::MidiKeyboardState& keyState)
        : keyboardState (keyState)
    {
        // Add 16 SamplerVoices so chords and overlapping release tails can ring out
        // without prematurely cutting off earlier notes.
        for (auto i = 0; i < 16; ++i)
            synth.addVoice (new juce::SamplerVoice());

        loadPianoSample();
    }

    /** Loads pianoC4.wav into memory as a SamplerSound pitched relative to Middle C (MIDI 60). */
    void loadPianoSample()
    {
        juce::AudioFormatManager formatManager;
        formatManager.registerBasicFormats(); // Registers built-in WAV/AIFF readers

        auto sampleFile = findPianoSampleFile();
        jassert (sampleFile.existsAsFile());

        std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (sampleFile));

        if (reader == nullptr)
            return;

        // Allow this single sample to respond to every MIDI note (0..127).
        juce::BigInteger allNotes;
        allNotes.setRange (0, 128, true);

        // MIDI note 60 is C4 (261.63 Hz); SamplerVoice will pitch-shift all other notes
        // by 2^((midiNote - 60) / 12) relative to this root note.
        constexpr int c4MidiNote = 60;

        // Compute the full clip length (+1s headroom) so the ~7s sample is not truncated.
        const double maxLengthSeconds = reader->sampleRate > 0.0
                                            ? (static_cast<double> (reader->lengthInSamples) / reader->sampleRate) + 1.0
                                            : 10.0;

        synth.clearSounds();
        synth.addSound (new juce::SamplerSound ("pianoC4",
                                                *reader,
                                                allNotes,
                                                c4MidiNote,
                                                0.0,   // 0s attack preserves the piano hammer transient
                                                0.2,   // 200ms release gives a smooth, click-free damper tail
                                                maxLengthSeconds));
    }

    void prepareToPlay (int /*samplesPerBlockExpected*/, double sampleRate) override
    {
        // Inform the synth and MIDI collector of the active sample rate for accurate pitch & timing.
        synth.setCurrentPlaybackSampleRate (sampleRate);
        midiCollector.reset (sampleRate);
    }

    void releaseResources() override {}

    void getNextAudioBlock (const juce::AudioSourceChannelInfo& bufferToFill) override
    {
        // Synthesiser::renderNextBlock adds into the destination buffer, so clear it first.
        bufferToFill.clearActiveBufferRegion();

        // Pull hardware MIDI messages timestamped for this block, then merge on-screen keyboard events.
        juce::MidiBuffer incomingMidi;
        midiCollector.removeNextBlockOfMessages (incomingMidi, bufferToFill.numSamples);

        keyboardState.processNextMidiBuffer (incomingMidi, bufferToFill.startSample,
                                             bufferToFill.numSamples, true);

        // Render active SamplerVoices for this audio block using the combined MIDI events.
        synth.renderNextBlock (*bufferToFill.buffer, incomingMidi,
                               bufferToFill.startSample, bufferToFill.numSamples);
    }

    juce::MidiMessageCollector* getMidiCollector()
    {
        return &midiCollector;
    }

private:
    /** Searches standard bundle, project, and user music locations for pianoC4.wav. */
    static juce::File findPianoSampleFile()
    {
        const juce::String fileName ("pianoC4.wav");

        // 1. Check inside a macOS .app bundle's Contents/Resources folder.
        auto appFile = juce::File::getSpecialLocation (juce::File::currentApplicationFile);
        auto bundleResource = appFile.getChildFile ("Contents/Resources").getChildFile (fileName);
        if (bundleResource.existsAsFile())
            return bundleResource;

        // 2. Check alongside the compiled executable binary.
        auto exeDir = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory();
        if (exeDir.getChildFile (fileName).existsAsFile())
            return exeDir.getChildFile (fileName);

        // 3. Walk up parent directories (e.g. from Builds/MacOSX/build/Debug) to find Resources/pianoC4.wav.
        for (auto dir = exeDir; dir.exists(); dir = dir.getParentDirectory())
        {
            auto candidate = dir.getChildFile ("Resources").getChildFile (fileName);
            if (candidate.existsAsFile())
                return candidate;

            if (dir.isRoot())
                break;
        }

        // 4. Check Resources/ under the current working directory.
        auto cwdCandidate = juce::File::getCurrentWorkingDirectory().getChildFile ("Resources").getChildFile (fileName);
        if (cwdCandidate.existsAsFile())
            return cwdCandidate;

        // 5. Fallback to the project's Resources folder and the user's Music directory.
        juce::File projectResource ("/Users/russell/Documents/JUCE/MyProjects/SynthUsingMidiInputTutorial/Resources/pianoC4.wav");
        if (projectResource.existsAsFile())
            return projectResource;

        auto musicFile = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile (fileName);
        if (musicFile.existsAsFile())
            return musicFile;

        return juce::File ("/Users/russell/Music/pianoC4.wav");
    }

    juce::MidiKeyboardState& keyboardState;
    juce::Synthesiser synth;
    juce::MidiMessageCollector midiCollector;
};

//==============================================================================
class MainContentComponent   : public juce::AudioAppComponent,
                               private juce::Timer
{
public:
    MainContentComponent()
        : synthAudioSource  (keyboardState),
          keyboardComponent (keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
    {
        addAndMakeVisible (midiInputListLabel);
        midiInputListLabel.setText ("MIDI Input:", juce::dontSendNotification);
        midiInputListLabel.attachToComponent (&midiInputList, true);

        auto midiInputs = juce::MidiInput::getAvailableDevices();
        addAndMakeVisible (midiInputList);
        midiInputList.setTextWhenNoChoicesAvailable ("No MIDI Inputs Enabled");

        juce::StringArray midiInputNames;
        for (auto input : midiInputs)
            midiInputNames.add (input.name);

        midiInputList.addItemList (midiInputNames, 1);
        midiInputList.onChange = [this] { setMidiInput (midiInputList.getSelectedItemIndex()); };

        for (auto input : midiInputs)
        {
            if (deviceManager.isMidiInputDeviceEnabled (input.identifier))
            {
                setMidiInput (midiInputs.indexOf (input));
                break;
            }
        }

        if (midiInputList.getSelectedId() == 0)
            setMidiInput (0);

        addAndMakeVisible (keyboardComponent);
        setAudioChannels (0, 2);

        setSize (600, 190);
        startTimer (400);
    }

    ~MainContentComponent() override
    {
        shutdownAudio();
    }

    void resized() override
    {
        midiInputList    .setBounds (200, 10, getWidth() - 210, 20);
        keyboardComponent.setBounds (10,  40, getWidth() - 20, getHeight() - 50);
    }

    void prepareToPlay (int samplesPerBlockExpected, double sampleRate) override
    {
        synthAudioSource.prepareToPlay (samplesPerBlockExpected, sampleRate);
    }

    void getNextAudioBlock (const juce::AudioSourceChannelInfo& bufferToFill) override
    {
        synthAudioSource.getNextAudioBlock (bufferToFill);
    }

    void releaseResources() override
    {
        synthAudioSource.releaseResources();
    }

private:
    void timerCallback() override
    {
        keyboardComponent.grabKeyboardFocus();
        stopTimer();
    }

    void setMidiInput (int index)
    {
        auto list = juce::MidiInput::getAvailableDevices();

        deviceManager.removeMidiInputDeviceCallback (list[lastInputIndex].identifier,
                                                     synthAudioSource.getMidiCollector()); // [12]

        auto newInput = list[index];

        if (! deviceManager.isMidiInputDeviceEnabled (newInput.identifier))
            deviceManager.setMidiInputDeviceEnabled (newInput.identifier, true);

        deviceManager.addMidiInputDeviceCallback (newInput.identifier, synthAudioSource.getMidiCollector()); // [13]
        midiInputList.setSelectedId (index + 1, juce::dontSendNotification);

        lastInputIndex = index;
    }

    //==========================================================================
    juce::MidiKeyboardState keyboardState;
    SynthAudioSource synthAudioSource;
    juce::MidiKeyboardComponent keyboardComponent;

    juce::ComboBox midiInputList;
    juce::Label midiInputListLabel;
    int lastInputIndex = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainContentComponent)
};
