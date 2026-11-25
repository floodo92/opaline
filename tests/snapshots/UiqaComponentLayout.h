#pragma once
// Generic component-tree layout dump for the uiqa harness.
//
// A custom-painted UI (Freqlet) has to expose its geometry by hand. A
// component-based UI (sliders, buttons, panels) does not: the tree already knows
// where everything is. This walks it and returns design-space rectangles, so
// onboarding a plugin costs a few lines instead of measuring pixels by eye.
//
// Rules the caller must respect:
//   - size the root exactly to the design canvas, so scale is 1 and there is no
//     offset; if not, pass the same scale/offset the probe uses,
//   - name the controls after their parameter id (setName / setComponentID);
//     without a name the item is still emitted, with an index-based id,
//   - invisible components are skipped: what the user cannot see cannot overlap.

#include <juce_gui_basics/juce_gui_basics.h>

#include <vector>

namespace uiqa
{
struct LayoutItem
{
    juce::String id;                 // name / componentID, or role+index
    juce::String role;               // knob | button | component
    juce::Rectangle<float> bounds;   // design space
};

inline juce::String roleFor (const juce::Component& c)
{
    if (dynamic_cast<const juce::Slider*> (&c) != nullptr) return "knob";
    if (dynamic_cast<const juce::Button*> (&c) != nullptr) return "button";
    return "component";
}

inline void collectTree (juce::Component& root, std::vector<LayoutItem>& out,
                         int& counter, float scale = 1.0f, float ox = 0.0f, float oy = 0.0f)
{
    for (int i = 0; i < root.getNumChildComponents(); ++i)
    {
        auto* c = root.getChildComponent (i);
        if (c == nullptr || ! c->isVisible())
            continue;

        // getLocalArea maps the child's bounds into the root's coordinates,
        // whatever the nesting depth.
        const auto r = root.getLocalArea (c, c->getLocalBounds()).toFloat();

        LayoutItem it;
        it.role   = roleFor (*c);
        it.id     = c->getName().isNotEmpty() ? c->getName() : c->getComponentID();
        if (it.id.isEmpty())
            it.id = it.role + juce::String (++counter);   // unico en todo el arbol

        it.bounds = { r.getX() * scale + ox, r.getY() * scale + oy,
                      r.getWidth() * scale, r.getHeight() * scale };

        out.push_back (it);
        collectTree (*c, out, counter, scale, ox, oy);
    }
}
} // namespace uiqa
