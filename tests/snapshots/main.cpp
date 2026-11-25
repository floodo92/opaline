// snapshot_main.cpp
//
// Headless harness: renders any registered juce::Component into a PNG.
// Wired via CMake (ENABLE_SNAPSHOT_TESTS=ON) — see CMakeLists.txt.
//
// Invocation:
//   ./snapshot --list                      # print registered stories, one per line
//   ./snapshot <name> <w> <h> <out.png>    # render a story
//
// Determinism levers:
//   - SoftwareImageType{} forces the same rasterizer on every OS.
//   - JUCE_DISABLE_COREGRAPHICS_FONT_SMOOTHING=1 kills macOS subpixel AA.
//   - runDispatchLoopUntil(16) lets ctor-scheduled layout/timers settle.

#include "SnapshotApi.h"
#include "UpdateChecker.h"
#include "UiqaComponentLayout.h"
#include "UiqaProbe.h"
#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cstdlib>
#include <iostream>

namespace snap
{
    inline namespace renderHelpers
    {
    int renderToFile (const std::string& name, int w, int h,
                             const juce::File& out)
    {
        auto it = registry().find (name);
        if (it == registry().end())
        {
            std::cerr << "unknown component: " << name << "\n";
            std::cerr << "run with --list to see registered stories\n";
            return 2;
        }

        const auto& story = it->second;
        if (w <= 0) w = story.defaultWidth  > 0 ? story.defaultWidth  : 400;
        if (h <= 0) h = story.defaultHeight > 0 ? story.defaultHeight : 300;

        auto component = story.make();
        component->setSize (w, h);

        // One message-thread pump so ctors that schedule layout/timers settle.
        juce::MessageManager::getInstance()->runDispatchLoopUntil (16);

        // Force SoftwareImageType for cross-platform byte-level reproducibility.
        juce::Image img (juce::Image::ARGB, w, h, true,
                         juce::SoftwareImageType {});
        {
            juce::Graphics g (img);
            component->paintEntireComponent (g, true);
        }

        out.getParentDirectory().createDirectory();
        out.deleteFile();

        juce::FileOutputStream fs (out);
        if (! fs.openedOk())
        {
            std::cerr << "cannot open " << out.getFullPathName() << "\n";
            return 3;
        }

        juce::PNGImageFormat png;
        return png.writeImageToStream (img, fs) ? 0 : 4;
    }

    inline void printList()
    {
        for (const auto& [name, story] : registry())
            std::cout << name << '|'
                      << story.defaultWidth  << '|'
                      << story.defaultHeight << '\n';
    }
    } // inline namespace renderHelpers
} // namespace snap

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI initialiser;
    juce::MessageManagerLock lock;

    if (argc >= 2 && std::string (argv[1]) == "--uiprobe")
    {
        // Drives the real editor with the shared engine. The plugin only builds
        // its own state (measured=true, like the stories) and hands it over.
        juce::File map, out = juce::File::getCurrentWorkingDirectory()
                                  .getChildFile ("uiprobe.json");

        for (int i = 2; i < argc; ++i)
        {
            const std::string a (argv[i]);
            if (a == "--out" && i + 1 < argc)
                out = juce::File::getCurrentWorkingDirectory().getChildFile (argv[++i]);
            else if (map == juce::File())
                map = juce::File::getCurrentWorkingDirectory().getChildFile (argv[i]);
        }

        constexpr int canvasW = 400;
        constexpr int canvasH = 460;

        auto proc = std::make_unique<OpalineAudioProcessor>();

        juce::ValueTree st ("OPALINE");
        st.setProperty ("measured", true, nullptr);
        for (auto& pid : { "shine", "bodyair", "output", "bypass" })
            if (auto* p = proc->apvts.getParameter (pid))
                st.setProperty (pid, p->getValue(), nullptr);

        juce::MemoryBlock mb;
        {
            juce::MemoryOutputStream mo (mb, false);
            st.writeToStream (mo);
        }
        proc->setStateInformation (mb.getData(), (int) mb.getSize());

        std::unique_ptr<juce::Component> ed (proc->createEditor());
        if (ed != nullptr)
            ed->setSize (canvasW, canvasH);

        juce::MessageManager::getInstance()->runDispatchLoopUntil (16);
        uiqa::ProbeHost host;
        host.editor = ed.get();
        host.apvts  = &proc->apvts;
        host.canvasW = (float) canvasW;
        host.canvasH = (float) canvasH;

        return uiqa::runProbe (host, map, out);
    }

    if (argc >= 2 && std::string (argv[1]) == "--uilayout")
    {
        // Dumps the real component tree in design space. The judgement lives in
        // uiqa (layout_check.py): here we only declare what the editor is.
        juce::File out;
        bool haveOut = false;

        for (int i = 2; i < argc; ++i)
        {
            const std::string a (argv[i]);
            if (a == "--out" && i + 1 < argc)
            {
                out = juce::File::getCurrentWorkingDirectory().getChildFile (argv[++i]);
                haveOut = true;
            }
            else if (! haveOut)
            {
                out = juce::File::getCurrentWorkingDirectory().getChildFile (argv[i]);
                haveOut = true;
            }
        }
        if (! haveOut)
            out = juce::File::getCurrentWorkingDirectory().getChildFile ("uilayout.json");

        constexpr int canvasW = 400;
        constexpr int canvasH = 460;

        auto proc = std::make_unique<OpalineAudioProcessor>();

        // Same state the stories use to reveal the real editor: without
        // "measured" the calibration gate covers the UI.
        juce::ValueTree st ("OPALINE");
        st.setProperty ("measured", true, nullptr);
        for (auto& pid : { "shine", "bodyair", "output", "bypass" })
            if (auto* p = proc->apvts.getParameter (pid))
                st.setProperty (pid, p->getValue(), nullptr);

        juce::MemoryBlock mb;
        {
            juce::MemoryOutputStream mo (mb, false);
            st.writeToStream (mo);
        }
        proc->setStateInformation (mb.getData(), (int) mb.getSize());

        std::unique_ptr<juce::Component> ed (proc->createEditor());
        if (ed != nullptr)
            ed->setSize (canvasW, canvasH);

        juce::MessageManager::getInstance()->runDispatchLoopUntil (16);

        std::vector<uiqa::LayoutItem> items;
        if (ed != nullptr)
        {
            int counter = 0;
            uiqa::collectTree (*ed, items, counter, 1.0f, 0.0f, 0.0f);
        }

        juce::var root (new juce::DynamicObject());
        auto* r = root.getDynamicObject();
        r->setProperty ("schema", "uiqa/layout@1");
        r->setProperty ("tab", 0);

        juce::var canvas (new juce::DynamicObject());
        canvas.getDynamicObject()->setProperty ("w", canvasW);
        canvas.getDynamicObject()->setProperty ("h", canvasH);
        r->setProperty ("canvas", canvas);

        juce::Array<juce::var> arr;
        for (const auto& it : items)
        {
            juce::var o (new juce::DynamicObject());
            auto* d = o.getDynamicObject();
            d->setProperty ("id", it.id);
            d->setProperty ("role", it.role);
            d->setProperty ("circle", false);
            d->setProperty ("x", it.bounds.getX());
            d->setProperty ("y", it.bounds.getY());
            d->setProperty ("w", it.bounds.getWidth());
            d->setProperty ("h", it.bounds.getHeight());
            arr.add (o);
        }
        r->setProperty ("items", arr);
        r->setProperty ("readouts", juce::Array<juce::var>());

        out.getParentDirectory().createDirectory();
        out.replaceWithText (juce::JSON::toString (root, false));

        std::printf ("uilayout: %d items -> %s\n",
                     (int) items.size(), out.getFullPathName().toRawUTF8());
        return 0;
    }

    if (argc >= 2 && std::string (argv[1]) == "--list")
    {
        ::snap::printList();
        return 0;
    }

    /* Chequeo determinista del comparador de versiones (sin red). */
    if (argc >= 2 && std::string (argv[1]) == "--update-logic")
    {
        struct Case { const char* a; const char* b; int want; };
        const Case cases[] = {
            { "1.3.0",  "1.4.0",  -1 },
            { "1.4.0",  "1.3.0",   1 },
            { "1.4.0",  "1.4.0",   0 },
            { "1.10.0", "1.9.9",   1 },
            { "2.0.0",  "1.10.0",  1 },
            { "1.4.10", "1.5.0",  -1 },
            { "v1.4.1", "1.4.0",   1 },
            { "1.4",    "1.4.0",   0 },
        };

        int failures = 0;
        for (const auto& c : cases)
        {
            const int got = floodo::update::compareVersions (c.a, c.b);
            if (got != c.want)
            {
                std::cerr << "compareVersions(" << c.a << ", " << c.b
                          << ") = " << got << ", se esperaba " << c.want << "\n";
                ++failures;
            }
        }

        const auto v = floodo::update::currentVersion();
        if (v.isEmpty() || v.startsWithChar ('v'))
        {
            std::cerr << "currentVersion() invalida: '" << v << "'\n";
            ++failures;
        }

        std::cout << "update-logic: " << (failures == 0 ? "OK" : "FAIL")
                  << " (version " << v << ")\n";
        return failures == 0 ? 0 : 1;
    }

    if (argc < 5)
    {
        std::cerr << "usage:\n"
                     "  " << (argc > 0 ? argv[0] : "snapshot")
                  << " <name> <width> <height> <out.png>\n"
                     "  " << (argc > 0 ? argv[0] : "snapshot")
                  << " --list\n"
                     "  " << (argc > 0 ? argv[0] : "snapshot")
                  << " --uilayout <out.json>\n"
                     "  " << (argc > 0 ? argv[0] : "snapshot")
                  << " --uiprobe <controlmap.json> [--out <report.json>]\n\n"
                     "registered stories:\n";
        for (const auto& [k, s] : ::snap::registry())
            std::cerr << "  " << k
                      << " (default " << s.defaultWidth << "x"
                      << s.defaultHeight << ")\n";
        return 1;
    }

    return ::snap::renderToFile (
        argv[1],
        std::atoi (argv[2]),
        std::atoi (argv[3]),
        juce::File::getCurrentWorkingDirectory().getChildFile (argv[4]));
}