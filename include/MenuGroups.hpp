#pragma once
// MenuGroups -- s104 (Scott): the long lists in short submenus. The filters
// and the adjustments, grouped once here for every menu that lists them: the
// main menu (Filter, New Filter Layer, Adjustments, New Adjustment Layer)
// and the Layers panel's two buttons.

#include "core/Adjust.hpp"
#include "core/Filter.hpp"

#include <giomm/menu.h>
#include <gtkmm/menubutton.h>
#include <gtkmm/popover.h>
#include <gtkmm/stack.h>

#include <algorithm>
#include <functional>
#include <string>
#include <vector>

namespace klimt::menus {

using MenuRef = Glib::RefPtr<Gio::Menu>;

// GTK finds a submenu's page by its LABEL, so two submenus of one name in one
// menu (Filter > Blur, New Filter Layer > Blur) would open the same page.
// `twin` zero-width spaces after the label keep the names apart, unseen.
inline MenuRef submenu(const MenuRef& into, std::string label, int twin = 0) {
    for (int i = 0; i < twin; ++i) label += "\u200B";
    auto m = Gio::Menu::create();
    into->append_submenu(label, m);
    return m;
}

inline MenuRef section(const MenuRef& into) {
    auto m = Gio::Menu::create();
    into->append_section(m);
    return m;
}

// Every filter `want` takes: repair first (Lens Correction, Sharpen, Blur,
// Noise), then effects. `add` appends one item to the menu it is given.
template <class Want, class Add>
void filters(const MenuRef& into, int twin, Want want, Add add) {
    using K = core::FilterKind;
    const auto wave = [](K k) { return k == K::Ripple || k == K::Wave || k == K::ZigZag; };
    const auto group = [&](const MenuRef& m, const char* g) {
        auto sub = submenu(m, g, twin);
        for (const auto k : core::filter::kinds())
            if (core::filter::group(k) == g && k != K::LensCorrection && !wave(k) && want(k)) add(sub, k);
        return sub;
    };
    auto repair = section(into);
    if (want(K::LensCorrection)) add(repair, K::LensCorrection);
    for (const char* g : {"Sharpen", "Blur", "Noise"}) group(repair, g);
    auto effects = section(into);
    auto distort = group(effects, "Distort");
    auto waves = submenu(section(distort), "Waves", twin);
    for (const auto k : core::filter::kinds())
        if (wave(k) && want(k)) add(waves, k);
    for (const char* g : {"Pixelate", "Render", "Stylize", "Other"}) group(effects, g);
}

// Every adjustment, by what it is for. One in no group still shows, below.
template <class Add>
void adjustments(const MenuRef& into, int twin, Add add) {
    using K = core::AdjustKind;
    struct Group { const char* label; std::vector<K> kinds; };
    static const std::vector<Group> groups{
        {"Tone", {K::BrightCon, K::Levels, K::Curves, K::Exposure}},
        {"Colour", {K::Vibrance, K::HueSat, K::ColourBalance, K::SelectiveColour, K::PhotoFilter, K::ChannelMixer, K::ColourLookup}},
        {"Black & White and Toning", {K::BlackWhite, K::Duotone, K::GradientMap}},
        {"Special", {K::Invert, K::Posterize, K::Threshold}},
    };
    std::vector<K> left = core::adjust::kinds();
    for (const auto& g : groups) {
        auto sub = submenu(into, g.label, twin);
        for (const auto k : g.kinds) { add(sub, k); std::erase(left, k); }
    }
    for (const auto k : left) add(into, k);
}

// s103 (Scott): submenus appear at once -- GTK slides each one in over
// 200 ms, felt at every step down. The popover is built once and kept, so
// this holds. No stack found (GTK changed inside): the slide stays.
inline void no_slide(Gtk::MenuButton& button) {
    auto* pop = button.get_popover();
    if (!pop) return;
    const std::function<Gtk::Stack*(Gtk::Widget*)> stack_in = [&](Gtk::Widget* w) -> Gtk::Stack* {
        if (auto* s = dynamic_cast<Gtk::Stack*>(w)) return s;
        for (auto* c = w->get_first_child(); c; c = c->get_next_sibling())
            if (auto* s = stack_in(c)) return s;
        return nullptr;
    };
    if (auto* s = stack_in(pop)) s->set_transition_type(Gtk::StackTransitionType::NONE);
}

}  // namespace klimt::menus
