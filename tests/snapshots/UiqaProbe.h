#pragma once
// Generic control probe for the uiqa harness.
//
// Drives a plugin's real editor with synthetic mouse events at design
// coordinates and checks that every mapped control moves the parameter it
// claims to own. The plugin supplies a Host (editor + APVTS + canvas) and the
// controlmap; everything else is here, so a new plugin writes ~15 lines.
//
// Contract (see harness/README.md):
//   - the editor is the real one, built in the state the user sees,
//   - coordinates are design space: screen = design * s + offset,
//   - the plugin declares, this engine judges,
//   - interaction "none" is a control the probe must NOT touch (e.g. a command
//     that waits for audio, like a Learn/Measure button).

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace uiqa
{
struct ProbeHost
{
    juce::Component* editor = nullptr;                            // real editor
    juce::AudioProcessorValueTreeState* apvts = nullptr;           // real state
    float canvasW = 0.0f, canvasH = 0.0f;                          // design canvas
    std::function<int()> currentPage;                              // optional
};

namespace detail
{
struct Rect2 { float x = 0, y = 0, w = 0, h = 0;
               juce::Point<float> centre() const { return { x + w * 0.5f, y + h * 0.5f }; } };

inline double dnum (const juce::var& v, double def = 0.0)
{
    if (v.isVoid() || v.isUndefined()) return def;
    return v.toString().getDoubleValue();
}

inline juce::String sstr (const juce::var& v)
{
    return v.isVoid() || v.isUndefined() ? juce::String() : v.toString();
}

inline bool readRect (const juce::var& v, Rect2& r)
{
    auto* o = v.getDynamicObject();
    if (o == nullptr) return false;
    r.x = (float) dnum (o->getProperty ("x"));
    r.y = (float) dnum (o->getProperty ("y"));
    r.w = (float) dnum (o->getProperty ("w"));
    r.h = (float) dnum (o->getProperty ("h"));
    return r.w > 0.0f && r.h > 0.0f;
}

inline juce::MouseEvent mkEvent (juce::Component& c, juce::Point<float> p, int clicks, bool dragged)
{
    // El boton izquierdo "apretado" importa: los juce::Button y muchos controles
    // consultan e.mods.isLeftButtonDown() para decidir si es un click real.
    return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(),
                             p, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier),
                             1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                             &c, &c, juce::Time::getCurrentTime(),
                             p, juce::Time::getCurrentTime(), clicks, dragged);
}

inline void clickAt (juce::Component& c, juce::Point<float> p)
{
    auto ev = mkEvent (c, p, 1, false);
    c.mouseDown (ev);
    c.mouseUp (ev);
}

inline void dragAt (juce::Component& c, juce::Point<float> from, juce::Point<float> to)
{
    auto down = mkEvent (c, from, 1, false);
    c.mouseDown (down);

    constexpr int steps = 6;
    for (int i = 1; i <= steps; ++i)
    {
        const float t = (float) i / (float) steps;
        auto ev = mkEvent (c, { from.x + (to.x - from.x) * t,
                                from.y + (to.y - from.y) * t }, 1, true);
        c.mouseDrag (ev);
    }

    auto up = mkEvent (c, to, 1, true);
    c.mouseUp (up);
}

inline juce::var toVar (const juce::String& id, const juce::String& kind,
                        const juce::String& param, const juce::String& expect,
                        const juce::String& status, const juce::String& detail,
                        double before, double after)
{
    juce::var o (new juce::DynamicObject());
    auto* d = o.getDynamicObject();
    d->setProperty ("id", id);
    d->setProperty ("kind", kind);
    d->setProperty ("param", param);
    d->setProperty ("expect", expect);
    d->setProperty ("status", status);
    d->setProperty ("detail", detail);
    if (before >= 0.0) d->setProperty ("before", before);
    if (after  >= 0.0) d->setProperty ("after",  after);
    return o;
}
} // namespace detail

inline int runProbe (const ProbeHost& host, const juce::File& mapFile, const juce::File& outFile)
{
    using namespace detail;

    if (host.editor == nullptr || host.apvts == nullptr)
    {
        std::cerr << "uiprobe: host sin editor o sin APVTS\n";
        return 2;
    }

    const auto root = juce::JSON::parse (mapFile);
    auto* map = root.getDynamicObject();
    if (map == nullptr)
    {
        std::cerr << "uiprobe: controlmap no parsea como objeto\n";
        return 2;
    }

    const auto canvasVar = map->getProperty ("canvas");
    const float cw = host.canvasW > 0.0f ? host.canvasW
                    : (float) juce::jmax (1.0, dnum (canvasVar.getDynamicObject() != nullptr
                        ? canvasVar.getDynamicObject()->getProperty ("w") : juce::var(), 100.0));
    const float ch = host.canvasH > 0.0f ? host.canvasH
                    : (float) juce::jmax (1.0, dnum (canvasVar.getDynamicObject() != nullptr
                        ? canvasVar.getDynamicObject()->getProperty ("h") : juce::var(), 100.0));

    const auto controls = map->getProperty ("controls");
    if (! controls.isArray())
    {
        std::cerr << "uiprobe: controlmap sin controls[]\n";
        return 2;
    }

    auto& comp = *host.editor;

    // Un editor headless no esta "visible" (nunca se colgo de un peer), y
    // Component::getComponentAt exige visibleFlag en el root. Sin esto el probe
    // no encuentra ningun hijo y todo falla como "no movement".
    comp.setVisible (true);

    const int w = comp.getWidth(), h = comp.getHeight();
    const float s  = juce::jmin ((float) w / cw, (float) h / ch);
    const float ox = ((float) w - cw * s) * 0.5f;
    const float oy = ((float) h - ch * s) * 0.5f;
    auto toScreen = [s, ox, oy] (juce::Point<float> d) { return juce::Point<float> (d.x * s + ox, d.y * s + oy); };

    auto tabCentre = [&controls] (int page, juce::Point<float>& out)
    {
        for (int i = 0; i < controls.size(); ++i)
        {
            auto* o = controls[i].getDynamicObject();
            if (o == nullptr) continue;
            if (sstr (o->getProperty ("kind")) != "tab") continue;
            if ((int) dnum (o->getProperty ("value"), -1.0) != page) continue;
            Rect2 r;
            if (readRect (o->getProperty ("rect"), r)) { out = r.centre(); return true; }
        }
        return false;
    };

    auto normOf = [&host] (const juce::String& id)
    {
        if (auto* p = host.apvts->getParameter (id)) return (double) p->getValue();
        return -1.0;
    };

    auto setMatches = [] (juce::RangedAudioParameter& p, double want, double tol)
    {
        if (auto* ch2 = dynamic_cast<juce::AudioParameterChoice*> (&p))
            return ch2->getIndex() == (int) std::lround (want);
        if (auto* b = dynamic_cast<juce::AudioParameterBool*> (&p))
            return (p.getValue() > 0.5f) == (want != 0.0);
        return std::abs ((double) p.convertFrom0to1 (p.getValue()) - want) <= tol;
    };

    juce::Array<juce::var> results;
    int nPass = 0, nFail = 0, nSkip = 0;
    int currentPage = host.currentPage ? host.currentPage() : 0;

    for (int i = 0; i < controls.size(); ++i)
    {
        auto* o = controls[i].getDynamicObject();
        if (o == nullptr) continue;

        const juce::String id     = sstr (o->getProperty ("id"));
        const juce::String kind   = sstr (o->getProperty ("kind"));
        const juce::String param  = sstr (o->getProperty ("param"));
        const juce::String inter  = o->hasProperty ("interaction") ? sstr (o->getProperty ("interaction")) : "click";
        const juce::String expect = o->hasProperty ("expect") ? sstr (o->getProperty ("expect"))
                                                             : (param.isEmpty() ? "none" : "change");

        const auto pageVar = o->getProperty ("page");
        const int page = pageVar.isVoid() ? -1 : (int) dnum (pageVar, -1.0);
        const double tol = dnum (o->getProperty ("tolerance"), 1.0e-3);
        const bool hasValue = o->hasProperty ("value") && ! o->getProperty ("value").isVoid();
        const double value = dnum (o->getProperty ("value"));

        Rect2 rect;
        const bool haveRect = readRect (o->getProperty ("rect"), rect);
        juce::Point<float> centre = haveRect ? rect.centre() : juce::Point<float>();
        if (auto* cvar = o->getProperty ("center").getDynamicObject())
            centre = { (float) dnum (cvar->getProperty ("x")), (float) dnum (cvar->getProperty ("y")) };
        const float radius = (float) dnum (o->getProperty ("radius"), 40.0);

        // A control declared without interaction must not be touched: a Learn or
        // Measure button typically waits for audio that a headless probe has none.
        if (inter == "none")
        {
            results.add (toVar (id, kind, param, expect, "SKIP",
                                "interaction none: no se toca", -1.0, -1.0));
            ++nSkip;
            continue;
        }

        if (kind == "tab")
        {
            if (! haveRect) { results.add (toVar (id, kind, param, expect, "SKIP", "sin rect", -1, -1)); ++nSkip; continue; }
            clickAt (comp, toScreen (centre));
            juce::MessageManager::getInstance()->runDispatchLoopUntil (16);
            if (host.currentPage) currentPage = host.currentPage();

            const bool ok = host.currentPage ? (currentPage == (int) std::lround (value)) : true;
            results.add (toVar (id, kind, param, expect, ok ? "PASS" : "FAIL",
                                "tab " + juce::String (currentPage), -1, -1));
            ok ? ++nPass : ++nFail;
            if (ok) currentPage = (int) std::lround (value);
            continue;
        }

        if (page >= 0 && page != currentPage)
        {
            juce::Point<float> tp;
            if (! tabCentre (page, tp))
            {
                results.add (toVar (id, kind, param, expect, "FAIL",
                                    "sin control tab para la pagina " + juce::String (page), -1, -1));
                ++nFail; continue;
            }
            clickAt (comp, toScreen (tp));
            juce::MessageManager::getInstance()->runDispatchLoopUntil (16);
            if (host.currentPage) currentPage = host.currentPage();
            if (currentPage != page)
            {
                results.add (toVar (id, kind, param, expect, "FAIL",
                                    "no se pudo ir a la pagina " + juce::String (page), -1, -1));
                ++nFail; continue;
            }
        }

        juce::RangedAudioParameter* prm = param.isEmpty() ? nullptr : host.apvts->getParameter (param);
        if (! param.isEmpty() && prm == nullptr)
        {
            results.add (toVar (id, kind, param, expect, "FAIL",
                                "param '" + param + "' no esta en el APVTS", -1, -1));
            ++nFail; continue;
        }

        const double before = prm != nullptr ? (double) prm->getValue() : -1.0;
        const double beforeReal = prm != nullptr ? (double) prm->convertFrom0to1 (prm->getValue()) : -1.0;

        // Un control sin parametro y sin expectativa no se puede verificar: es un
        // comando (abrir Settings), no un mando.
        if (prm == nullptr && expect == "none")
        {
            results.add (toVar (id, kind, param, expect, "SKIP",
                                "sin parametro que verificar", -1.0, -1.0));
            ++nSkip; continue;
        }

        // El editor puede ser un canvas pintado (Freqlet: el evento va al root) o
        // un arbol de componentes (Opaline: hay que despachar al componente bajo
        // el punto). Se arma la cadena deepest->root y se prueba en orden hasta
        // que el valor cambia: asi el motor sirve para los dos tipos de UI.
        const auto screenPt = toScreen (centre);
        std::vector<juce::Component*> chain;
        if (auto* deep = comp.getComponentAt (screenPt.roundToInt()))
        {
            for (auto* c = deep; c != nullptr; c = c->getParentComponent())
            {
                chain.push_back (c);
                if (c == &comp) break;
            }
        }
        if (chain.empty()) chain.push_back (&comp);

        auto satisfied = [&] (double after) -> bool
        {
            if (expect == "change") return std::abs (after - before) > 1.0e-4;
            if (expect == "set" && prm != nullptr) return setMatches (*prm, value, tol);
            return true;
        };

        juce::Component* usedTarget = nullptr;
        for (auto* target : chain)
        {
            const auto localFrom = target->getLocalPoint (&comp, screenPt);

            if (kind == "knob" || (kind != "slider" && ! haveRect))
            {
                const bool down = beforeReal >= 0.0 && before > 0.5;
                const float dy = radius * 1.2f;
                auto localTo = target->getLocalPoint (&comp,
                                   toScreen ({ centre.x, centre.y + (down ? dy : -dy) }));
                dragAt (*target, localFrom, localTo);
            }
            else if (haveRect)
            {
                if (kind == "slider")
                {
                    const bool high = before <= 0.5;
                    const float fx = high ? 0.85f : 0.15f;
                    auto p0 = toScreen ({ rect.x + rect.w * fx, rect.centre().y });
                    auto p1 = toScreen ({ rect.x + rect.w * (high ? 0.92f : 0.08f), rect.centre().y });
                    dragAt (*target, target->getLocalPoint (&comp, p0),
                                      target->getLocalPoint (&comp, p1));
                }
                else
                {
                    clickAt (*target, localFrom);
                }
            }
            else
            {
                break;
            }

            juce::MessageManager::getInstance()->runDispatchLoopUntil (16);

            const double now = prm != nullptr ? (double) prm->getValue() : -1.0;
            if (satisfied (now))
            {
                usedTarget = target;
                break;
            }
        }

        juce::MessageManager::getInstance()->runDispatchLoopUntil (16);

        const double after = prm != nullptr ? (double) prm->getValue() : -1.0;

        bool ok = satisfied (after);

        juce::String detail = juce::String (before, 4) + " -> " + juce::String (after, 4);
        if (prm != nullptr && expect == "set")
            detail += " (want " + juce::String (value, 3) + ")";
        if (! ok && expect == "change")
        {
            detail = "no movement: " + detail + " [tocados: ";
            for (auto* c : chain)
            {
                const auto n = c->getName();
                detail += (n.isNotEmpty() ? n : juce::String (typeid (*c).name()));
                detail += " ";
            }
            detail += "]";
        }
        if (ok && usedTarget != nullptr)
            detail += " via " + juce::String (usedTarget->getName().isNotEmpty()
                                              ? usedTarget->getName()
                                              : juce::String (typeid (*usedTarget).name()));

        results.add (toVar (id, kind, param, expect, ok ? "PASS" : "FAIL", detail, before, after));
        ok ? ++nPass : ++nFail;
    }

    juce::var out (new juce::DynamicObject());
    auto* od = out.getDynamicObject();
    od->setProperty ("schema", "uiqa/uiprobe@1");
    od->setProperty ("plugin", sstr (map->getProperty ("plugin")));
    od->setProperty ("generated", juce::Time::getCurrentTime().toISO8601 (true));

    juce::var canvas (new juce::DynamicObject());
    canvas.getDynamicObject()->setProperty ("w", cw);
    canvas.getDynamicObject()->setProperty ("h", ch);
    od->setProperty ("canvas", canvas);

    juce::var size (new juce::DynamicObject());
    size.getDynamicObject()->setProperty ("w", w);
    size.getDynamicObject()->setProperty ("h", h);
    od->setProperty ("size", size);

    od->setProperty ("checks", results);

    juce::var summary (new juce::DynamicObject());
    summary.getDynamicObject()->setProperty ("total", nPass + nFail + nSkip);
    summary.getDynamicObject()->setProperty ("pass", nPass);
    summary.getDynamicObject()->setProperty ("fail", nFail);
    summary.getDynamicObject()->setProperty ("skip", nSkip);
    od->setProperty ("summary", summary);
    od->setProperty ("ok", nFail == 0);

    outFile.getParentDirectory().createDirectory();
    outFile.replaceWithText (juce::JSON::toString (out, false));

    for (int i = 0; i < results.size(); ++i)
    {
        auto* d = results[i].getDynamicObject();
        std::printf ("%-4s %-18s %-12s %s\n",
                     d->getProperty ("status").toString().toRawUTF8(),
                     d->getProperty ("id").toString().toRawUTF8(),
                     d->getProperty ("param").toString().toRawUTF8(),
                     d->getProperty ("detail").toString().toRawUTF8());
    }

    std::printf ("uiprobe: %d checks -> PASS %d, FAIL %d, SKIP %d\n",
                 nPass + nFail + nSkip, nPass, nFail, nSkip);

    return nFail == 0 ? 0 : 1;
}
} // namespace uiqa
