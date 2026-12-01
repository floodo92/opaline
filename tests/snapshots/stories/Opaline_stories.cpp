// Opaline_stories.cpp
//
// Story: renders the full compact one-knob editor headlessly.
// Golden target: tests/snapshots/golden/opaline_mockup_400.png
// (mock 960x1112 downscaled to the 400x460 design canvas).
#include "../SnapshotApi.h"
#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>
#include <memory>
#include <utility>

struct OpalineEditorHolder : public juce::Component
{
    std::unique_ptr<OpalineAudioProcessor> proc;
    std::unique_ptr<OpalineAudioProcessorEditor> editor;

    OpalineEditorHolder()
    {
        setOpaque (true);
    }

    void resized() override
    {
        if (editor != nullptr)
            editor->setBounds (getLocalBounds());
    }
};

REGISTER_COMPONENT_SIZED (OpalineFull, []{
    auto h = std::make_unique<OpalineEditorHolder>();

    h->proc   = std::make_unique<OpalineAudioProcessor>();
    h->editor = std::unique_ptr<OpalineAudioProcessorEditor> (
        static_cast<OpalineAudioProcessorEditor*> (h->proc->createEditor()));
    h->addAndMakeVisible (h->editor.get());
    h->editor->setSize (floodo::brand::canvasW, floodo::brand::canvasH);

    // Valores de partida = los del mockup aprobado (opaline_design.html:
    // SHINE 0, BODY/AIR 0, OUTPUT 70) para que el diff sea comparable 1:1.
    if (auto* p = h->proc->apvts.getParameter ("shine"))
        p->setValueNotifyingHost (p->convertTo0to1 (0.0f));
    if (auto* p = h->proc->apvts.getParameter ("bodyair"))
        p->setValueNotifyingHost (p->convertTo0to1 (0.0f));
    if (auto* p = h->proc->apvts.getParameter ("output"))
        p->setValueNotifyingHost (p->convertTo0to1 (70.0f));

    // Sin audio los meters salen apagados y no se puede evaluar su diseño.
    // Empujamos un tono (≈ −14 dBFS, nivel de voz típico) por processBlock:
    // así los niveles son REALES, no valores decorativos.
    constexpr double sr = 48000.0;
    constexpr int    bs = 512;
    h->proc->prepareToPlay (sr, bs);

    {
        juce::AudioBuffer<float> buf (2, bs);
        juce::MidiBuffer midi;
        double phase = 0.0;
        const double inc = juce::MathConstants<double>::twoPi * 220.0 / sr;

        for (int blk = 0; blk < 80; ++blk)
        {
            for (int i = 0; i < bs; ++i)
            {
                const auto s = (float) (0.2 * std::sin (phase));
                phase += inc;
                buf.setSample (0, i, s);
                buf.setSample (1, i, s);
            }
            h->proc->processBlock (buf, midi);
        }
    }

    // El smoothing de los meters converge dentro de paint(), y el snapshot
    // pinta una sola vez. Forzamos unos frames contra un Image descartable
    // para que el render muestre el estado asentado.
    {
        juce::Image warm (juce::Image::ARGB, 400, 460, true);
        for (int i = 0; i < 60; ++i)
        {
            juce::Graphics g (warm);
            h->paintEntireComponent (g, false);
        }
    }

    return h;
}, 400, 460);

// State activo de los botones del header (BYPASS verde cSafe en ON,
// MEASURE encendido). El story OpalineFull mantiene ambos en reposo.
REGISTER_COMPONENT_SIZED (OpalineButtonsOn, []{
    auto h = std::make_unique<OpalineEditorHolder>();

    h->proc   = std::make_unique<OpalineAudioProcessor>();
    h->editor = std::unique_ptr<OpalineAudioProcessorEditor> (
        static_cast<OpalineAudioProcessorEditor*> (h->proc->createEditor()));
    h->addAndMakeVisible (h->editor.get());
    h->editor->setSize (floodo::brand::canvasW, floodo::brand::canvasH);

    if (auto* p = h->proc->apvts.getParameter ("shine"))
        p->setValueNotifyingHost (p->convertTo0to1 (0.0f));
    if (auto* p = h->proc->apvts.getParameter ("bodyair"))
        p->setValueNotifyingHost (p->convertTo0to1 (0.0f));
    if (auto* p = h->proc->apvts.getParameter ("output"))
        p->setValueNotifyingHost (p->convertTo0to1 (70.0f));

    // Enciende el toggle de BYPASS a través del APVTS (estado real del botón).
    if (auto* p = h->proc->apvts.getParameter ("bypass"))
        p->setValueNotifyingHost (p->convertTo0to1 (1.0f));

    {
        juce::Image warm (juce::Image::ARGB, 400, 460, true);
        for (int i = 0; i < 30; ++i)
        {
            juce::Graphics g (warm);
            h->paintEntireComponent (g, false);
        }
    }

    return h;
}, 400, 460);

// Pista MONO (bus 1-in): valida que el meter R también se mueva (espejo L→R)
// en vez de quedar muerto.
REGISTER_COMPONENT_SIZED (OpalineMono, []{
    auto h = std::make_unique<OpalineEditorHolder>();

    h->proc = std::make_unique<OpalineAudioProcessor>();
    h->proc->setPlayConfigDetails (1, 1, 48000.0, 512);
    h->editor = std::unique_ptr<OpalineAudioProcessorEditor> (
        static_cast<OpalineAudioProcessorEditor*> (h->proc->createEditor()));
    h->addAndMakeVisible (h->editor.get());
    h->editor->setSize (floodo::brand::canvasW, floodo::brand::canvasH);

    if (auto* p = h->proc->apvts.getParameter ("shine"))
        p->setValueNotifyingHost (p->convertTo0to1 (0.0f));
    if (auto* p = h->proc->apvts.getParameter ("output"))
        p->setValueNotifyingHost (p->convertTo0to1 (70.0f));

    constexpr double sr = 48000.0;
    constexpr int    bs = 512;
    h->proc->prepareToPlay (sr, bs);

    juce::AudioBuffer<float> buf (1, bs);
    juce::MidiBuffer midi;
    double phase = 0.0;
    const double inc = juce::MathConstants<double>::twoPi * 220.0 / sr;
    for (int blk = 0; blk < 80; ++blk)
    {
        for (int i = 0; i < bs; ++i)
        {
            buf.setSample (0, i, (float) (0.2 * std::sin (phase)));
            phase += inc;
        }
        h->proc->processBlock (buf, midi);
    }

    {
        juce::Image warm (juce::Image::ARGB, 400, 460, true);
        for (int i = 0; i < 60; ++i)
        {
            juce::Graphics g (warm);
            h->paintEntireComponent (g, false);
        }
    }

    return h;
}, 400, 460);
// Probe de contrato opaque: el LedMeter compacto debe cubrir TODO su rect
// (alpha=255) sobre una imagen transparente. Si deja huecos, en el DAW esos
// huecos muestran los p�xeles del frame anterior -> ghosting del texto.
REGISTER_COMPONENT_SIZED (MeterCompact, []{
    auto m = std::make_unique<floodo::brand::LedMeter>();
    m->setCompact (true);
    m->setChannelLabels ("L", "R");
    m->setLevelProvider ([]{ return std::make_pair (0.2f, 0.2f); });
    return m;
}, 72, 104);

// Frame completo (one-knob) a la vista: sesión recall con "measured" persistido
// (setStateInformation) revela el editor real; el gate de primera calibración
// NO se muestra. Valores de partida del mockup (SHINE 0, BODY/AIR 0, OUTPUT
// 70) + audio estéreo para footer "48.0 kHz · STEREO" y meters vivos.
REGISTER_COMPONENT_SIZED (OpalineFrameReady, []{
    auto h = std::make_unique<OpalineEditorHolder>();

    h->proc = std::make_unique<OpalineAudioProcessor>();
    juce::ValueTree st ("OPALINE");
    st.setProperty ("measured", true, nullptr);
    for (auto& pid : { "shine", "bodyair", "output", "bypass" })
    {
        auto* p = h->proc->apvts.getParameter (pid);
        st.setProperty (pid, p->getValue(), nullptr);
    }
    juce::MemoryBlock mb;
    juce::MemoryOutputStream mo (mb, false);
    st.writeToStream (mo);
    h->proc->setStateInformation (mb.getData(), (int) mb.getSize());

    h->editor = std::unique_ptr<OpalineAudioProcessorEditor> (
        static_cast<OpalineAudioProcessorEditor*> (h->proc->createEditor()));
    h->addAndMakeVisible (h->editor.get());
    h->editor->setSize (floodo::brand::canvasW, floodo::brand::canvasH);

    if (auto* p = h->proc->apvts.getParameter ("shine"))
        p->setValueNotifyingHost (p->convertTo0to1 (0.0f));
    if (auto* p = h->proc->apvts.getParameter ("bodyair"))
        p->setValueNotifyingHost (p->convertTo0to1 (0.0f));
    if (auto* p = h->proc->apvts.getParameter ("output"))
        p->setValueNotifyingHost (p->convertTo0to1 (70.0f));

    constexpr double sr = 48000.0;
    constexpr int    bs = 512;
    h->proc->setRateAndBufferSizeDetails (sr, bs);
    h->proc->prepareToPlay (sr, bs);

    {
        juce::AudioBuffer<float> buf (2, bs);
        juce::MidiBuffer midi;
        double phase = 0.0;
        const double inc = juce::MathConstants<double>::twoPi * 220.0 / sr;
        for (int blk = 0; blk < 80; ++blk)
        {
            for (int i = 0; i < bs; ++i)
            {
                const auto s = (float) (0.2 * std::sin (phase));
                phase += inc;
                buf.setSample (0, i, s);
                buf.setSample (1, i, s);
            }
            h->proc->processBlock (buf, midi);
        }
    }

    {
        juce::Image warm (juce::Image::ARGB, 400, 460, true);
        for (int i = 0; i < 60; ++i)
        {
            juce::Graphics g (warm);
            h->paintEntireComponent (g, false);
        }
    }

    return h;
}, 400, 460);

// Settings + updates: overlay real sobre el editor (estado "measured" para
// que el gate de calibracion no lo tape). Simula una version publicada para
// ver el boton contextual de descarga y el badge del engranaje.
REGISTER_COMPONENT_SIZED (OpalineSettings, []{
    auto h = std::make_unique<OpalineEditorHolder>();

    h->proc = std::make_unique<OpalineAudioProcessor>();
    juce::ValueTree st ("OPALINE");
    st.setProperty ("measured", true, nullptr);
    for (auto& pid : { "shine", "bodyair", "output", "bypass" })
        if (auto* p = h->proc->apvts.getParameter (pid))
            st.setProperty (pid, p->getValue(), nullptr);

    juce::MemoryBlock mb;
    {
        juce::MemoryOutputStream mo (mb, false);
        st.writeToStream (mo);
    }
    h->proc->setStateInformation (mb.getData(), (int) mb.getSize());

    h->editor = std::unique_ptr<OpalineAudioProcessorEditor> (
        static_cast<OpalineAudioProcessorEditor*> (h->proc->createEditor()));
    h->addAndMakeVisible (h->editor.get());
    h->editor->setSize (floodo::brand::canvasW, floodo::brand::canvasH);

    floodo::update::Result r;
    r.current     = floodo::update::currentVersion();
    r.latest      = "9.9.9";
    r.status      = floodo::update::Result::Status::Available;
    r.downloadUrl = "https://floodo.com.ar/";
    h->editor->applyUpdateResult (r);
    h->editor->openSettings();

    {
        juce::Image warm (juce::Image::ARGB, 400, 460, true);
        for (int i = 0; i < 30; ++i)
        {
            juce::Graphics g (warm);
            h->paintEntireComponent (g, false);
        }
    }

    return h;
}, 400, 460);
// Badge del engranaje: version publicada mayor, sin abrir Settings. Valida el
// punto accent y que el gear siga leyendose solo en el header.
REGISTER_COMPONENT_SIZED (OpalineUpdateBadge, []{
    auto h = std::make_unique<OpalineEditorHolder>();

    h->proc = std::make_unique<OpalineAudioProcessor>();
    juce::ValueTree st ("OPALINE");
    st.setProperty ("measured", true, nullptr);
    for (auto& pid : { "shine", "bodyair", "output", "bypass" })
        if (auto* p = h->proc->apvts.getParameter (pid))
            st.setProperty (pid, p->getValue(), nullptr);

    juce::MemoryBlock mb;
    {
        juce::MemoryOutputStream mo (mb, false);
        st.writeToStream (mo);
    }
    h->proc->setStateInformation (mb.getData(), (int) mb.getSize());

    h->editor = std::unique_ptr<OpalineAudioProcessorEditor> (
        static_cast<OpalineAudioProcessorEditor*> (h->proc->createEditor()));
    h->addAndMakeVisible (h->editor.get());
    h->editor->setSize (floodo::brand::canvasW, floodo::brand::canvasH);

    if (auto* p = h->proc->apvts.getParameter ("output"))
        p->setValueNotifyingHost (p->convertTo0to1 (70.0f));

    floodo::update::Result r;
    r.current = floodo::update::currentVersion();
    r.latest  = "9.9.9";
    r.status  = floodo::update::Result::Status::Available;
    h->editor->applyUpdateResult (r);

    {
        juce::Image warm (juce::Image::ARGB, 400, 460, true);
        for (int i = 0; i < 30; ++i)
        {
            juce::Graphics g (warm);
            h->paintEntireComponent (g, false);
        }
    }

    return h;
}, 400, 460);
// Settings en estado "al dia": es el que ilustra el manual (el usuario ya
// tiene la version publicada). Determinista, sin red.
REGISTER_COMPONENT_SIZED (OpalineSettingsCurrent, []{
    auto h = std::make_unique<OpalineEditorHolder>();

    h->proc = std::make_unique<OpalineAudioProcessor>();
    juce::ValueTree st ("OPALINE");
    st.setProperty ("measured", true, nullptr);
    for (auto& pid : { "shine", "bodyair", "output", "bypass" })
        if (auto* p = h->proc->apvts.getParameter (pid))
            st.setProperty (pid, p->getValue(), nullptr);

    juce::MemoryBlock mb;
    {
        juce::MemoryOutputStream mo (mb, false);
        st.writeToStream (mo);
    }
    h->proc->setStateInformation (mb.getData(), (int) mb.getSize());

    h->editor = std::unique_ptr<OpalineAudioProcessorEditor> (
        static_cast<OpalineAudioProcessorEditor*> (h->proc->createEditor()));
    h->addAndMakeVisible (h->editor.get());
    h->editor->setSize (floodo::brand::canvasW, floodo::brand::canvasH);

    floodo::update::Result r;
    r.current = floodo::update::currentVersion();
    r.latest  = floodo::update::currentVersion();
    r.status  = floodo::update::Result::Status::UpToDate;
    r.notesUrl = "https://floodo.com.ar/plugins/opaline.html";
    h->editor->applyUpdateResult (r);
    h->editor->openSettings();

    {
        juce::Image warm (juce::Image::ARGB, 400, 460, true);
        for (int i = 0; i < 30; ++i)
        {
            juce::Graphics g (warm);
            h->paintEntireComponent (g, false);
        }
    }

    return h;
}, 400, 460);