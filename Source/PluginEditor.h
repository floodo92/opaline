#pragma once
#include "PluginProcessor.h"
#include "UpdateChecker.h"
#include "UI/Knob.h"
#include "UI/LedMeter.h"
#include "UI/Module.h"

#include <cmath>

/* Editor de OPALINE — rediseño "instrumento de precisión" (serie free).
   Canvas 400×460 (coords de diseño; el editor escala la Frame como unidad):
     ┌──────────────────────────────┐
     │ OPALINE        [BYPASS][MEAS] │  header #0e1013 sobre canvas #060708
     │ VOCAL POLISH                  │
     ├──────────────────────────────┤
     │  IN ▬▬          OUT ▬▬       │  meters 72×104 (título + L/R + dB)
     │         ╭──────╮             │
     │         │SHINE │             │  hero: pocillo + disco de acero
     │         ╰──────╯             │         + índices + arco de valor
     │  BODY/AIR        OUTPUT       │
     │ 48.0 kHz · STEREO   ● READY  │  footer inset
     └──────────────────────────────┘
   Geometría exacta y por qué: ver opaline_design.html (fuente de verdad). */

/* Look & feel de los botones del header (MEASURE / BYPASS).
   Placa plana grafito + hairline, sin relieve. El estado activo sube un
   escalón la superficie y enciende el sheen ópalo de 24x2 en el borde
   superior: es la ÚNICA concesión de marca del layout. */
class OpalineButtonsLAF : public juce::LookAndFeel_V4
{
public:
    void drawButtonBackground (juce::Graphics& g, juce::Button& b,
                               const juce::Colour&, bool hover, bool isDown) override
    {
        const bool on  = b.getToggleState();
        const bool bps = (b.getComponentID() == "bypass");
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);

        g.setColour (on ? juce::Colour (floodo::brand::panelMid)
                        : juce::Colour (floodo::brand::panel));
        g.fillRoundedRectangle (r, floodo::brand::rSm);

        if (hover && ! on)
        {
            g.setColour (juce::Colours::white.withAlpha (0.04f));
            g.fillRoundedRectangle (r, floodo::brand::rSm);
        }

        /* Pressed: la placa se hunde — overlay oscuro sutil */
        if (isDown)
        {
            g.setColour (juce::Colours::black.withAlpha (0.10f));
            g.fillRoundedRectangle (r, floodo::brand::rSm);
        }

        /* Sheen superior — 24x2 px centrado en el borde superior.
           MEASURE: gradiente ópalo (concesión de marca).
           BYPASS:  verde cSafe (estado "seguro/enpasado" del bypass,
           intención documentada en OPALINE_CONTEXT.md). */
        if (on)
        {
            juce::Rectangle<float> bar (r.getCentreX() - 12.0f, r.getY(), 24.0f, 2.0f);
            if (bps)
            {
                g.setColour (juce::Colour (floodo::brand::cSafe).withAlpha (0.85f));
                g.fillRoundedRectangle (bar, 1.0f);
            }
            else
            {
                juce::ColourGradient sg (floodo::brand::opalCold(), bar.getX(), bar.getY(),
                                         floodo::brand::opalWarm(), bar.getRight(), bar.getY(), false);
                sg.addColour (0.55, floodo::brand::accent());
                g.setGradientFill (sg);
                g.fillRoundedRectangle (bar, 1.0f);
            }
        }

        g.setColour (on ? floodo::brand::lineStrong() : floodo::brand::line());
        g.drawRoundedRectangle (r, floodo::brand::rSm, 1.0f);
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b,
                          bool, bool) override
    {
        /* Inter sólo tiene la instancia 400 disponible (fuente variable):
            el 500 del diseño cae a 400. Escala con la placa: los pills del
            header (28px) quedan en 9; el MEASURE del gate (46px) lee grande. */
        const float fs = juce::jmax (9.0f, b.getHeight() * 0.30f);
        g.setFont (floodo::brand::font ({ floodo::brand::FontId::Inter, fs,
                                          0.08f, false, true, 500 }));
        g.setColour (b.getToggleState() ? juce::Colour (floodo::brand::textHi)
                                        : juce::Colour (floodo::brand::textMid));
        g.drawText (b.getButtonText(), b.getLocalBounds(),
                    juce::Justification::centred, false);
    }
};

/* Look & feel plano para acciones secundarias dentro de Settings
   ("SKIP THIS VERSION" / "SHOW AGAIN"): sin placa, solo tipografia. */
class OpalineLinkLAF : public juce::LookAndFeel_V4
{
public:
    void drawButtonBackground (juce::Graphics&, juce::Button&,
                               const juce::Colour&, bool, bool) override {}

    void drawButtonText (juce::Graphics& g, juce::TextButton& b,
                          bool, bool) override
    {
        g.setFont (floodo::brand::font ({ floodo::brand::FontId::Inter,
                                          juce::jmax (8.0f, b.getHeight() * 0.55f),
                                          0.08f, false, true, 500 }));
        g.setColour (b.isMouseOver() ? juce::Colour (floodo::brand::textHi)
                                     : juce::Colour (floodo::brand::textDim));
        g.drawText (b.getButtonText(), b.getLocalBounds(),
                    juce::Justification::centredLeft, false);
    }
};

/* Interruptor de marca (pill 32x16) — el ToggleButton nativo rompe el
   lenguaje visual del panel. */
class OpalineSwitch : public juce::Button
{
public:
    OpalineSwitch() : juce::Button ("switch")
    {
        setClickingTogglesState (true);
        setTriggeredOnMouseDown (true);
    }

    void paintButton (juce::Graphics& g, bool, bool) override
    {
        auto b = getLocalBounds().toFloat().reduced (0.5f);
        const float h = b.getHeight();
        const bool on = getToggleState();

        g.setColour (on ? floodo::brand::accentAlpha (0.90f)
                        : juce::Colours::white.withAlpha (0.08f));
        g.fillRoundedRectangle (b, h * 0.5f);

        if (! on)
        {
            g.setColour (floodo::brand::line());
            g.drawRoundedRectangle (b, h * 0.5f, 1.0f);
        }

        const float kd = h - 4.0f;
        const float kx = on ? b.getRight() - kd - 2.0f : b.getX() + 2.0f;
        g.setColour (on ? juce::Colour (floodo::brand::panel)
                        : juce::Colour (floodo::brand::textDim));
        g.fillEllipse (kx, b.getY() + 2.0f, kd, kd);
    }
};

/* Engranaje del header: abre Settings. El punto accent de update se pinta
   DENTRO del boton, asi que el click sigue abriendo Settings (el dot no
   intercepta nada). */
class OpalineGearButton : public juce::Button
{
public:
    OpalineGearButton() : juce::Button ("Settings")
    {
        setTooltip ("Settings and updates");
        setTriggeredOnMouseDown (true);   /* trackpad robusto en macOS */
    }

    bool updateAvailable = false;

    void paintButton (juce::Graphics& g, bool hover, bool down) override
    {
        auto b = getLocalBounds().toFloat();

        if (hover || down)
        {
            g.setColour (juce::Colours::white.withAlpha (down ? 0.10f : 0.05f));
            g.fillRoundedRectangle (b.reduced (1.0f), floodo::brand::rSm);
        }

        const auto c = b.getCentre();
        const float r = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f;

        g.setColour (juce::Colour (hover || down ? floodo::brand::textHi
                                                 : floodo::brand::textMid));

        /* Aro + 8 dientes: lee como engranaje a 18 px. */
        g.drawEllipse (c.x - r * 0.46f, c.y - r * 0.46f,
                       r * 0.92f, r * 0.92f, 1.2f);

        for (int i = 0; i < 8; ++i)
        {
            const float a = juce::MathConstants<float>::twoPi * (float) i / 8.0f;
            const auto dir = juce::Point<float> (std::cos (a), std::sin (a));
            g.drawLine (juce::Line<float> (c + dir * (r * 0.50f),
                                           c + dir * (r * 0.78f)), 1.5f);
        }

        g.fillEllipse (c.x - 1.2f, c.y - 1.2f, 2.4f, 2.4f);

        if (updateAvailable)
        {
            const auto dot = juce::Rectangle<float> (6.5f, 6.5f)
                                 .withCentre ({ b.getRight() - 4.5f, b.getY() + 4.5f });
            g.setColour (juce::Colour (floodo::brand::panel));
            g.fillEllipse (dot.expanded (1.5f));
            g.setColour (floodo::brand::accent());
            g.fillEllipse (dot);
        }
    }
};

class OpalineAudioProcessorEditor : public juce::AudioProcessorEditor,
                                    private juce::Timer
{
public:
    explicit OpalineAudioProcessorEditor (OpalineAudioProcessor&);
    ~OpalineAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    /* Abre Settings (gear del header). Publico tambien para el harness de
       snapshots, que necesita renderizar el overlay. */
    void openSettings();

    /* Aplica un resultado del chequeo (cache o red) a badge + Settings. */
    void applyUpdateResult (const floodo::update::Result& r);

private:
    struct Frame : juce::Component
    {
        explicit Frame (OpalineAudioProcessorEditor& owner);
        void paint (juce::Graphics&) override;
        void resized() override;

        OpalineAudioProcessorEditor& ed;

        /* size + pad(8)*2 = canvas: hero 156, chicos 72 */
        floodo::brand::Knob shineKnob  { 140 };
        floodo::brand::Knob bodyAirKnob{ 56 };
        floodo::brand::Knob outputKnob { 56 };
        floodo::brand::LedMeter inMeter, outMeter;

        juce::TextButton measureBtn;
        juce::TextButton bypassBtn;
        OpalineGearButton settingsBtn;   /* abre Settings (y muestra el update) */

        /* Footer: izquierda = dato real de sesión, derecha = estado del MEASURE
           (pintado a mano: dot de color + texto). */
        juce::Label  measureStatus;
        juce::String statusRight  { "READY" };
        juce::Colour statusColour { juce::Colour (floodo::brand::textLo) };

        std::unique_ptr<floodo::brand::KnobAttachment> shineAtt, bodyAirAtt, outputAtt;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAtt;
        std::unique_ptr<OpalineButtonsLAF> laf { new OpalineButtonsLAF() };
    };

    /* Gate de primera calibración (mismo patrón del Pro, portado a la free):
       instancia virgen → SOLO la pantalla de MEASURE. El audio NUNCA se
       bloquea (la UI manda: a Shine 0 la cadena es transparente). Al
       confirmar el perfil se revela el one-knob completo con el SHINE ya
       colocado. Escape: tras un intento fallido aparece CONTINUE WITHOUT
       CALIBRATION. Un recall de sesión medido NUNCA muestra el gate. */
    struct GateOverlay : juce::Component
    {
        explicit GateOverlay (OpalineAudioProcessorEditor& owner);
        void paint (juce::Graphics&) override;
        void resized() override;

        OpalineAudioProcessorEditor& ed;
        juce::TextButton measureGateBtn, skipGateBtn;
        std::unique_ptr<OpalineButtonsLAF> laf { new OpalineButtonsLAF() };
    };

    /* Settings + updates. Overlay opaco a tamaño completo; el contenido se
       dibuja en el canvas de diseño (400x460) y se escala con `scale` para
       mantener la tipografia nitida en cualquier tamaño de ventana. */
    struct SettingsOverlay : juce::Component
    {
        explicit SettingsOverlay (OpalineAudioProcessorEditor& owner);
        void paint (juce::Graphics&) override;
        void resized() override;

        /* Redibuja textos, boton contextual y toggle desde ed.updateResult. */
        void refreshUpdate();

        juce::Rectangle<int> design (float x, float y, float w, float h) const
        {
            return { (int) std::round (x * scale), (int) std::round (y * scale),
                     (int) std::round (w * scale), (int) std::round (h * scale) };
        }

        OpalineAudioProcessorEditor& ed;
        juce::TextButton actionBtn, skipBtn, doneBtn;
        OpalineSwitch autoSwitch;
        std::unique_ptr<OpalineButtonsLAF> laf { new OpalineButtonsLAF() };
        std::unique_ptr<OpalineLinkLAF>   linkLaf { new OpalineLinkLAF() };

        juce::String statusLine { "Not checked yet." };
        juce::Colour statusColour { juce::Colour (floodo::brand::textDim) };
        float scale = 1.0f;
    };

    void measurePressed();
    void timerCallback() override;
    void positionShineForProfile();
    void updateFooter();
    void updateGateVisibility();
    void runManualCheck();

    OpalineAudioProcessor& proc;
    Frame frame;
    GateOverlay gate;
    SettingsOverlay settings;
    floodo::update::UpdateChecker updateChecker;
    floodo::update::Result updateResult;
    bool gateDismissed = false;   // "CONTINUE WITHOUT CALIBRATION" (por instancia)
    float currentScale = 1.0f;
    bool measuring = false;
    bool pendingPosition = false;
    int debounceTicks = 0;   // UI espera al confirm del hilo de audio antes de juzgar

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OpalineAudioProcessorEditor)
};