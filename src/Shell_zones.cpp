#include "core/Raw.hpp"   // s085
#include "core/Patterns.hpp"   // s033: the pattern library
#include "core/Recents.hpp"   // s054
#include <gtkmm/grid.h>   // s031: the canvas and its rulers
#include "Shell.hpp"
#include "widgets/Wheel.hpp"   // s036
#include "Log.hpp"

#include <adwaita.h>
#include <gtkmm/cssprovider.h>
#include <gtkmm/headerbar.h>
#include <gtkmm/overlay.h>
#include <gtkmm/paned.h>
#include <glibmm/main.h>
#include <glibmm/miscutils.h>
#include <gtkmm/scrolledwindow.h>

#include <algorithm>
#include <gtkmm/separator.h>
#include <gtkmm/stackswitcher.h>
#include <gtkmm/styleprovider.h>
#include <gdkmm/display.h>
#include <gdkmm/texture.h>   // s049: the About button's picture
#include <gtkmm/image.h>

// Shell_zones.cpp -- ZONES. The window's frame (docs/ui.md), the dock, and the
// menu model.

namespace klimt {

void Shell::build_shell() {  // zone: header + rail | strip/canvas | dock + status
    set_title("Klimt");
    set_default_size(1280, 800);

    // A little CSS for the regions' edges (the rest is libadwaita's look).
    auto css = Gtk::CssProvider::create();
    css->load_from_data(
        ".klimt-rail { padding: 0; }\n"
        ".klimt-chrome { background-color: alpha(@window_fg_color, 0.035); }\n"
        ".klimt-edge-bottom { border-bottom: 1px solid alpha(@borders, 0.9); }\n"
        ".klimt-edge-top { border-top: 1px solid alpha(@borders, 0.9); }\n"
        ".klimt-edge-right { border-right: 1px solid alpha(@borders, 0.9); }\n"
        // The hiding tabs -- Sudoku's drawer tab, in libadwaita's colours:
        // invisible until hovered, always present and clickable (CSS only).
        ".klimt-edge-tab-left, .klimt-edge-tab-right {"
        "  background-color: alpha(@headerbar_bg_color, 0.92); color: @window_fg_color;"
        "  border: 1px solid alpha(@borders, 0.9); min-width: 18px; min-height: 160px;"
        "  font-size: 15px; opacity: 0; transition: opacity 160ms ease; }\n"
        ".klimt-edge-tab-left { border-left: none; border-radius: 0 10px 10px 0;"
        "  box-shadow: 2px 0 8px alpha(black, 0.3); }\n"
        ".klimt-edge-tab-right { border-right: none; border-radius: 10px 0 0 10px;"
        "  box-shadow: -2px 0 8px alpha(black, 0.3); }\n"
        ".klimt-edge-tab-left:hover, .klimt-edge-tab-right:hover { opacity: 1; }\n");
    if (auto display = Gdk::Display::get_default())
        Gtk::StyleContext::add_provider_for_display(display, css, GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);

    // ── the header: the app mark | the document | undo, redo, menu ──
    auto header = Gtk::make_managed<Gtk::HeaderBar>();
    // s049 (Scott): The Dancer's face in colour, not the symbolic mark --
    // "after seeing the full picture a user will recognise her". 24 px; the
    // 48 px picture on a 2x screen, chosen again when the scale changes.
    {
        auto* face = Gtk::make_managed<Gtk::Image>();
        face->set_pixel_size(24);
        const auto pick = [face] {
            const bool hi = face->get_scale_factor() > 1;
            try {
                face->set(Gdk::Texture::create_from_resource(hi ? "/io/github/scott8420/Klimt/images/klimt-about-button-48.png"
                                                                : "/io/github/scott8420/Klimt/images/klimt-about-button-24.png"));
            } catch (const Glib::Error&) {
                face->set_from_icon_name("klimt-logo-symbolic");
            }
        };
        pick();
        face->property_scale_factor().signal_changed().connect(pick);
        m_logo_button.set_child(*face);
    }
    m_logo_button.set_has_frame(false);
    m_logo_button.set_tooltip_text("About Klimt");
    m_logo_button.set_action_name("win.about");
    header->pack_start(m_logo_button);
    // s007: Open beside the mark, GNOME's place for it.
    m_open_button.set_label("Open");
    m_open_button.set_action_name("win.open");
    m_open_button.set_tooltip_text("Open an image or a Klimt document  (Ctrl+O)");
    header->pack_start(m_open_button);

    m_title = ADW_WINDOW_TITLE(adw_window_title_new("Untitled", ""));
    // s092 (the photo sweep -- an Adwaita CRITICAL on quitting): a Layers
    // repaint queued from idle ran after the window's widgets were disposed
    // and named the title. GLib nulls this pointer when the title goes.
    g_object_add_weak_pointer(G_OBJECT(m_title), reinterpret_cast<gpointer*>(&m_title));
    gtk_header_bar_set_title_widget(header->gobj(), GTK_WIDGET(m_title));

    m_menu_button.set_icon_name("open-menu-symbolic");
    m_menu_button.set_menu_model(build_menu());
    // s103 (Scott): submenus appear at once -- GTK slides each one in over
    // 200 ms, felt at every step down. The popover is built once and kept, so
    // this holds. No stack found (GTK changed inside): the slide stays.
    if (auto* pop = m_menu_button.get_popover()) {
        const std::function<Gtk::Stack*(Gtk::Widget*)> stack_in = [&](Gtk::Widget* w) -> Gtk::Stack* {
            if (auto* s = dynamic_cast<Gtk::Stack*>(w)) return s;
            for (auto* c = w->get_first_child(); c; c = c->get_next_sibling())
                if (auto* s = stack_in(c)) return s;
            return nullptr;
        };
        if (auto* s = stack_in(pop)) s->set_transition_type(Gtk::StackTransitionType::NONE);
    }
    m_menu_button.set_tooltip_text("Main menu");
    header->pack_end(m_menu_button);
    // s054 (Scott): no Export button here -- File > Export (Ctrl+Shift+E) is enough.
    m_redo_button.set_icon_name("edit-redo-symbolic");
    m_redo_button.set_action_name("win.redo");
    header->pack_end(m_redo_button);
    m_undo_button.set_icon_name("edit-undo-symbolic");
    m_undo_button.set_action_name("win.undo");
    header->pack_end(m_undo_button);
    set_titlebar(*header);

    // ── the body: rail | (strip over canvas) ────────────────────────────────
    m_rail.add_css_class("klimt-chrome");
    m_rail.add_css_class("klimt-edge-right");
    m_rail.signal_tool().connect(sigc::mem_fun(*this, &Shell::on_tool));
    // s029: right-click a tool in the rail, or the canvas -- the tool's settings.
    m_rail.signal_settings().connect([this](const std::string& id, Gtk::Widget* b) { if (b) show_tool_settings(id, *b, nullptr); });
    m_canvas.signal_settings_at().connect([this](double x, double y) {
        if (!ContextStrip::has_settings(m_rail.tool())) return;
        const Gdk::Rectangle r(static_cast<int>(x), static_cast<int>(y), 1, 1);
        show_tool_settings(m_rail.tool(), m_canvas, &r);
    });
    m_body.append(m_rail);

    auto strip_box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL);
    strip_box->add_css_class("klimt-chrome");
    strip_box->add_css_class("klimt-edge-bottom");
    // s008: the strip scrolls sideways when the window is narrower than a
    // tool's options -- it must never make the WINDOW wider (the Wand's
    // options pushed the dock off screen, seen under Xvfb).
    auto strip_scroll = Gtk::make_managed<Gtk::ScrolledWindow>();
    strip_scroll->set_policy(Gtk::PolicyType::AUTOMATIC, Gtk::PolicyType::NEVER);
    strip_scroll->set_propagate_natural_height(true);
    strip_scroll->set_child(m_strip);
    strip_box->append(*strip_scroll);
    build_tabs(m_centre);   // s020: the document tabs, over the strip
    m_strip_box = strip_box;
    m_centre.append(*strip_box);
    // s031: the canvas with its rulers -- the corner, the top, the left.
    m_hruler = std::make_unique<RulerView>(m_canvas, true);
    m_vruler = std::make_unique<RulerView>(m_canvas, false);
    auto canvas_grid = Gtk::make_managed<Gtk::Grid>();
    canvas_grid->attach(m_ruler_corner, 0, 0);
    canvas_grid->attach(*m_hruler, 1, 0);
    canvas_grid->attach(*m_vruler, 0, 1);
    canvas_grid->attach(m_canvas, 1, 1);
    m_canvas.set_hexpand(true);
    m_canvas.set_vexpand(true);
    m_centre.append(*canvas_grid);
    m_centre.set_hexpand(true);
    // The rail's hiding tab rides the CANVAS side of the rail (on the rail
    // itself it covered the tools' buttons).
    auto centre = Gtk::make_managed<Gtk::Overlay>();
    centre->set_child(m_centre);
    centre->add_overlay(m_rail_tab);
    centre->set_hexpand(true);
    m_body.append(*centre);

    // ── the dock at the right, collapsible (libadwaita's split view) ────────
    m_split = ADW_OVERLAY_SPLIT_VIEW(adw_overlay_split_view_new());
    adw_overlay_split_view_set_sidebar_position(m_split, GTK_PACK_END);
    // The dock's width is exactly m_dock_width (min = max); its tab's drag
    // changes it (s006). The fraction is moot with min = max.
    adw_overlay_split_view_set_min_sidebar_width(m_split, m_dock_width);
    adw_overlay_split_view_set_max_sidebar_width(m_split, m_dock_width);
    adw_overlay_split_view_set_sidebar_width_fraction(m_split, 1.0);
    adw_overlay_split_view_set_collapsed(m_split, FALSE);
    adw_overlay_split_view_set_enable_show_gesture(m_split, FALSE);
    adw_overlay_split_view_set_enable_hide_gesture(m_split, FALSE);
    // The content carries the dock's hiding tab at its right edge -- the
    // dock's edge while it's open, the window's edge when it's hidden.
    auto content = Gtk::make_managed<Gtk::Overlay>();
    content->set_child(m_body);
    content->add_overlay(m_dock_tab);
    m_rail_tab.signal_toggle().connect([this] { set_rail(!m_rail.get_visible()); });
    m_dock_tab.signal_toggle().connect([this] {
        set_dock(!adw_overlay_split_view_get_show_sidebar(m_split));
    });
    m_dock_tab.signal_drag_begin().connect([this] {
        if (!adw_overlay_split_view_get_show_sidebar(m_split)) set_dock(true);
        // From the dock's REAL width: its content has a minimum, and a width
        // asked for below it is not what's on screen (seen under Xvfb, s006).
        m_dock_width = std::max(m_dock_width, m_dock.get_width());
        m_drag_from = m_dock_width;
    });
    m_dock_tab.signal_drag_end().connect([this] {
        if (auto lg = log::get(log::Area::Shell)) lg->info("dock: width {}", m_dock.get_width());
    });
    m_dock_tab.signal_drag_by().connect([this](double dx) {
        // Dragging LEFT widens the dock. Clamped so neither side vanishes.
        int min_w = 0, nat = 0, b1 = 0, b2 = 0;
        m_dock.measure(Gtk::Orientation::HORIZONTAL, -1, min_w, nat, b1, b2);
        const int lo = std::max(260, min_w);
        const int w = std::clamp(static_cast<int>(m_drag_from - dx), lo, std::max(lo, get_width() / 2));
        if (w == m_dock_width) return;
        m_dock_width = w;
        adw_overlay_split_view_set_min_sidebar_width(m_split, w);
        adw_overlay_split_view_set_max_sidebar_width(m_split, w);
    });
    // Toasts ("Deleted “Hair”  Undo") over the picture's side only. s093 (the
    // canvas sweep): over the whole window, a toast sat on the dock's foot --
    // "■ in Actions stops" lay over the ■, and Channels' Save was under the
    // "Saved as Alpha 1" toast for the next two seconds.
    m_toasts = ADW_TOAST_OVERLAY(adw_toast_overlay_new());
    adw_toast_overlay_set_child(m_toasts, GTK_WIDGET(content->gobj()));
    adw_overlay_split_view_set_content(m_split, GTK_WIDGET(m_toasts));
    adw_overlay_split_view_set_sidebar(m_split, GTK_WIDGET(build_dock().gobj()));
    gtk_widget_set_vexpand(GTK_WIDGET(m_split), TRUE);
    m_outer.append(*Glib::wrap(GTK_WIDGET(m_split)));

    // ── the status line ─────────────────────────────────────────────────────
    auto status_box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL);
    status_box->add_css_class("klimt-chrome");
    status_box->add_css_class("klimt-edge-top");
    status_box->append(m_status);
    m_status.set_zoom("100%");
    m_status.signal_cancel().connect(sigc::mem_fun(*this, &Shell::on_job_cancel));
    m_outer.append(*status_box);

    gtk_window_set_child(GTK_WINDOW(gobj()), GTK_WIDGET(m_outer.gobj()));

    // The canvas surround follows dark / light (neutral either way).
    auto* sm = adw_style_manager_get_default();
    m_canvas.set_dark(adw_style_manager_get_dark(sm));
    g_signal_connect(sm, "notify::dark", G_CALLBACK(+[](AdwStyleManager* m, GParamSpec*, gpointer self) {
        auto* sh = static_cast<Shell*>(self);
        const bool dark = adw_style_manager_get_dark(m);
        sh->m_canvas.set_dark(dark);
        if (sh->m_hruler) { sh->m_hruler->set_dark(dark); sh->m_vruler->set_dark(dark); sh->m_ruler_corner.set_dark(dark); }   // s031
    }), this);
    if (m_hruler) {   // s031
        const bool dark = adw_style_manager_get_dark(sm);
        m_hruler->set_dark(dark);
        m_vruler->set_dark(dark);
        m_ruler_corner.set_dark(dark);
    }
}

// The dock: ONE inspector (Properties) over the stack (Layers, Channels,
// History as tabs on one part) -- docs/ui.md 5.
Gtk::Widget& Shell::build_dock() {  // zone
    m_dock.add_css_class("klimt-chrome");
    // s013: an adjustment's controls can be tall -- Properties and the
    // tabs share the dock through a divider you can drag; each side scrolls.
    auto props = Gtk::make_managed<Gtk::ScrolledWindow>();
    props->set_name("dock.properties");
    props->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
    props->set_child(m_properties);
    widgets::wheel_scrolls_panel(*props);   // s036: scrolling past a slider leaves it be
    auto lower = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);

    auto tabs = Gtk::make_managed<Gtk::StackSwitcher>();
    tabs->set_name("dock.tabs");   // s092: the canvas sweep clicks its buttons (Layers, Channels, History, Actions)
    tabs->set_stack(m_dock_stack);
    tabs->set_halign(Gtk::Align::FILL);   // s096: icons, so the strip spans the dock without setting its width
    tabs->set_margin_start(8);
    tabs->set_margin_end(8);
    tabs->set_margin_top(8);
    tabs->set_margin_bottom(4);
    lower->append(*tabs);

    m_layers.set_margin_start(8);
    m_layers.set_margin_end(8);
    m_layers.set_margin_bottom(6);
    m_dock_stack.add(m_layers, "layers", "Layers");
    // s016: the saved selections (colour channels and spot inks come later).
    m_dock_stack.add(m_channels, "channels", "Channels");
    m_history.set_margin_start(8);
    m_history.set_margin_end(8);
    m_history.set_margin_bottom(8);
    m_dock_stack.add(m_history, "history", "History");
    m_actions_panel.set_margin_start(8);   // s084
    m_actions_panel.set_margin_end(8);
    m_actions_panel.set_margin_bottom(8);
    m_dock_stack.add(m_actions_panel, "actions", "Actions");
    // s096 (Scott: "can the tabs be icons so the sidebar does not take up too
    // much space"): the tab strip set the dock's narrowest width -- four
    // word buttons. Now icons, each with a hint that teaches the panel.
    {
        const struct { const char* name; const char* icon; const char* hint; } tabs_info[] = {
            {"layers", "klimt-tab-layers-symbolic",
             "Layers -- the picture's layers, groups, masks, adjustment and filter layers.\n"
             "Drag a row to reorder; double-click a name to rename; the eye shows / hides."},
            {"channels", "klimt-tab-channels-symbolic",
             "Channels -- the colour channels and your saved selections.\n"
             "Ctrl-click one to load it as a selection; the button below saves the selection."},
            {"history", "klimt-tab-history-symbolic",
             "History -- every step you've taken in this picture.\n"
             "Click a step to go back to it (Ctrl+Z / Ctrl+Shift+Z step by one)."},
            {"actions", "klimt-tab-actions-symbolic",
             "Actions -- record steps (+), play them on another picture (\u25b6),\n"
             "or run them over a folder: File > Automate > Batch."},
        };
        for (const auto& t : tabs_info) m_dock_stack.get_page(*m_dock_stack.get_child_by_name(t.name))->property_icon_name() = t.icon;
        // The switcher's buttons, in page order: the hints on them.
        int i = 0;
        for (auto* b = tabs->get_first_child(); b && i < 4; b = b->get_next_sibling(), ++i) {
            b->set_tooltip_text(tabs_info[i].hint);
            b->set_name(std::string("dock.tab.") + tabs_info[i].name);
        }
    }
    m_dock_stack.set_vexpand(true);
    lower->append(m_dock_stack);
    auto split = Gtk::make_managed<Gtk::Paned>(Gtk::Orientation::VERTICAL);
    split->set_name("dock.split");
    split->set_start_child(*props);
    split->set_end_child(*lower);
    split->set_resize_start_child(false);
    split->set_shrink_start_child(true);
    split->set_shrink_end_child(false);
    // s014 m4: where Scott left it last time (360 the first time).
    m_prefs_file = Glib::build_filename(Glib::get_user_config_dir(), "klimt", "prefs.json");
    m_prefs = core::load_prefs(m_prefs_file);
    if (!m_prefs.raw_develop.empty()) core::raw::set_defaults(core::raw::develop_parse(m_prefs.raw_develop));   // s085
    apply_colour_settings();   // s070: the working CMYK / Gray
    if (m_hruler) {   // s031: the rulers as left last time
        const auto u = core::rulers::from_key(m_prefs.ruler_unit);
        m_hruler->set_unit(u);
        m_vruler->set_unit(u);
        show_rulers(m_prefs.rulers);
    }
    m_strip.set_presets_file(Glib::build_filename(Glib::get_user_config_dir(), "klimt", "brushes.json"));   // s021
    AdjustEditor::set_presets_file(Glib::build_filename(Glib::get_user_config_dir(), "klimt", "adjustments.json"));   // s065
    m_strip.set_defaults_file(Glib::build_filename(Glib::get_user_config_dir(), "klimt", "tools.json"));     // s029
    core::pattern::set_library_dir(Glib::build_filename(Glib::get_user_config_dir(), "klimt", "patterns"));   // s033
    split->set_position(m_prefs.dock_split);
    split->property_position().signal_changed().connect([this, split] {
        if (!get_mapped()) return;   // GTK settling the layout, not a drag
        const int at = split->get_position();
        if (at < 120 || at == m_prefs.dock_split) return;
        m_prefs.dock_split = at;
        if (m_prefs_soon.connected()) m_prefs_soon.disconnect();
        m_prefs_soon = Glib::signal_timeout().connect([this] {
            if (!core::save_prefs(m_prefs_file, m_prefs))
                if (auto lg = log::get(log::Area::Shell)) lg->warn("prefs: couldn't write {}", m_prefs_file);
            return false;
        }, 600);
    });
    split->set_vexpand(true);
    m_dock.append(*split);
    return m_dock;
}

// s101 (Scott): the main menu, short -- every verb in a submenu, the submenus
// in the order a picture is worked: File (in and out), Edit, Image (size,
// tone, colour), Select, Layer, Filter, View. Inside each, sections follow the
// work too. The names are the ones the hints and docs use ("Layer > Layer
// Mask"): move an item and grep for its path.
Glib::RefPtr<Gio::Menu> Shell::build_menu() {  // zone: hamburger model
    auto menu = Gio::Menu::create();
    auto section = [](const Glib::RefPtr<Gio::Menu>& into) {
        auto s = Gio::Menu::create();
        into->append_section(s);
        return s;
    };
    auto submenu = [](const Glib::RefPtr<Gio::Menu>& into, const char* label) {
        auto s = Gio::Menu::create();
        into->append_submenu(label, s);
        return s;
    };

    auto start = section(menu);
    auto work = section(menu);
    auto look = section(menu);
    auto app = section(menu);

    // ── File: start, bring in, save, deliver ──
    auto file = submenu(start, "File");
    auto f_open = section(file);
    f_open->append("New…", "win.new");
    f_open->append("Open…", "win.open");
    // s054 (Scott): Open Recent -- the last files opened or saved, newest first.
    m_recent_menu = submenu(f_open, "Open Recent");
    m_recents_file = Glib::build_filename(Glib::get_user_config_dir(), "klimt", "recent.json");
    m_recents = core::load_recents(m_recents_file);
    sync_recents();
    auto f_place = section(file);
    f_place->append("Place Embedded…", "win.place-embedded");   // s082: a smart layer
    f_place->append("Place Linked…", "win.place-linked");
    auto f_save = section(file);
    f_save->append("Save", "win.save");
    f_save->append("Save As…", "win.save-as");
    f_save->append("Export…", "win.export");
    auto f_auto = section(file);
    auto au = submenu(f_auto, "Automate");   // s084
    au->append("Actions", "win.actions-show");
    au->append("Batch…", "win.batch");
    section(file)->append("Close Tab", "win.tab-close");   // s020

    // ── Edit: step back, the clipboard, fill, transform, set up ──
    auto edit = submenu(start, "Edit");
    m_edit_menu = section(edit);   // relabelled live by update_undo_ui()
    m_edit_menu->append("Undo", "win.undo");
    m_edit_menu->append("Redo", "win.redo");
    m_edit_menu->append("Fade…", "win.fade");   // s020: relabelled with the step it fades
    auto cb = section(edit);   // s096: the clipboard
    cb->append("Cut", "win.cut");
    cb->append("Copy", "win.copy");
    cb->append("Copy Merged", "win.copy-merged");
    cb->append("Paste", "win.paste");
    cb->append("Paste in Place", "win.paste-in-place");
    auto e_fill = section(edit);
    auto fill = submenu(e_fill, "Fill");
    fill->append("Foreground", "win.fill-fg");
    fill->append("Background", "win.fill-bg");
    fill->append("Content-Aware", "win.fill-content-aware");   // s088: LaMa, a new layer
    e_fill->append("Delete Selected Pixels", "win.delete-selection");
    e_fill->append("Define Pattern", "win.define-pattern");   // s033
    // s011: transforms -- the selection's pixels, or the whole layer.
    auto e_tr = section(edit);
    e_tr->append("Free Transform", "win.free-transform");
    auto tr = submenu(e_tr, "Transform");
    auto kinds = section(tr);   // s099: the box, already in that kind (Ctrl+T, then the strip's button)
    kinds->append("Skew", "win.transform-skew");
    kinds->append("Distort", "win.transform-distort");
    kinds->append("Perspective", "win.transform-perspective");
    kinds->append("Warp", "win.transform-warp");
    kinds->append("Envelope", "win.transform-envelope");
    auto flips = section(tr);
    flips->append("Flip Horizontal", "win.flip-h");
    flips->append("Flip Vertical", "win.flip-v");
    flips->append("Rotate 90° Clockwise", "win.rotate-cw");
    flips->append("Rotate 90° Counter Clockwise", "win.rotate-ccw");
    flips->append("Rotate 180°", "win.rotate-180");
    auto e_set = section(edit);
    e_set->append("Colour Settings…", "win.colour-settings");   // s070
    e_set->append("AI Models…", "win.ai-models");               // s089: what the local AI verbs need

    // ── Image (s009 m2): the frame, the tone, the colour space ──
    auto image = submenu(work, "Image");
    auto i_size = section(image);
    i_size->append("Image Size…", "win.image-size");
    i_size->append("Canvas Size…", "win.canvas-size");
    i_size->append("Crop to Selection", "win.crop-selection");
    i_size->append("Reveal All", "win.reveal-all");
    auto turn = submenu(i_size, "Image Rotation");   // s011 m3: the whole canvas turned
    turn->append("180°", "win.canvas-180");
    turn->append("90° Clockwise", "win.canvas-cw");
    turn->append("90° Counter Clockwise", "win.canvas-ccw");
    turn->append("Arbitrary…", "win.canvas-rotate");
    turn->append("Flip Canvas Horizontal", "win.canvas-flip-h");
    turn->append("Flip Canvas Vertical", "win.canvas-flip-v");
    auto i_tone = section(image);
    auto autos = submenu(i_tone, "Auto Correct");   // s078
    autos->append("Auto Tone", "win.auto-tone");
    autos->append("Auto Contrast", "win.auto-contrast");
    autos->append("Auto Color", "win.auto-color");
    autos->append("Auto White Balance", "win.auto-white");
    auto adj = submenu(i_tone, "Adjustments");   // s013: on the pixels, for good
    for (const auto k : core::adjust::kinds())
        adj->append(std::string(core::adjust::label(k)) + (core::adjust::settingless(k) ? "" : "…"), "win.adjust-apply-" + std::string(core::adjust::key(k)));
    auto i_colour = section(image);   // s068
    auto mode = submenu(i_colour, "Mode");
    mode->append("RGB Colour", "win.mode-rgb");
    mode->append("Grayscale", "win.mode-gray");
    mode->append("CMYK Colour", "win.mode-cmyk");
    mode->append("Lab Colour", "win.mode-lab");
    i_colour->append("Assign Profile…", "win.profile-assign");
    i_colour->append("Convert to Profile…", "win.profile-convert");

    // ── Select (s008): make it, refine it, keep it ──
    auto sel = submenu(work, "Select");
    auto s_all = section(sel);
    s_all->append("All", "win.select-all");
    s_all->append("Deselect", "win.deselect");
    s_all->append("Inverse", "win.select-invert");
    auto s_make = section(sel);
    s_make->append("Subject", "win.select-subject");              // s086: a local model
    s_make->append("Color Range…", "win.select-range");          // s024
    s_make->append("Load Layer as Selection", "win.layer-selection");   // s099: = Ctrl-click its icon
    auto s_refine = section(sel);
    s_refine->append("Refine to Edges", "win.refine-edges");      // s038: the rough selection (or path) to the figure's edge
    s_refine->append("Feather…", "win.select-feather");
    auto mod = submenu(s_refine, "Modify");   // s011 m4
    mod->append("Border…", "win.select-border");
    mod->append("Smooth…", "win.select-smooth");
    mod->append("Expand…", "win.select-expand");
    mod->append("Contract…", "win.select-contract");
    s_refine->append("Edit in Quick Mask Mode", "win.quick-mask");   // s016
    auto s_keep = section(sel);
    s_keep->append("Save Selection", "win.select-save");          // s016: to the Channels tab
    auto paths = submenu(s_keep, "Paths");   // s035
    auto p_make = section(paths);
    p_make->append("Make Path from Selection", "win.path-make-work");
    p_make->append("Make Path from Layer Mask", "win.path-from-mask");   // s081: the picked layer's outline
    p_make->append("Make Path from Transparency", "win.path-from-transparency");
    p_make->append("Make Path…", "win.path-make");   // s081: any source, the tolerance
    auto p_use = section(paths);
    p_use->append("Load Path as Selection", "win.path-selection");
    p_use->append("Clipping Path…", "win.clipping-path");   // s080

    // ── Layer: add, arrange, mask and style, bring together ──
    auto layer = submenu(work, "Layer");
    auto l_new = section(layer);
    l_new->append("New Layer", "win.layer-new");
    l_new->append("New Group", "win.layer-new-group");
    auto nal = submenu(l_new, "New Adjustment Layer");   // s013
    for (const auto k : core::adjust::kinds())
        nal->append(std::string(core::adjust::label(k)) + "…", "win.adjust-new-" + std::string(core::adjust::key(k)));
    auto nfl = submenu(l_new, "New Filter Layer");   // s030
    for (const auto k : core::filter::kinds())
        nfl->append(std::string(core::filter::label(k)), "win.filter-layer-" + std::string(core::filter::key(k)));
    auto l_do = section(layer);
    l_do->append("Duplicate", "win.layer-duplicate");
    m_dup_to_menu = submenu(l_do, "Duplicate To");   // s022: the other tabs, kept by sync_duplicate_to()
    l_do->append("Rename", "win.layer-rename");
    l_do->append("Delete", "win.layer-delete");
    auto arr = submenu(l_do, "Arrange");
    arr->append("Group Layers", "win.layer-group");
    arr->append("Ungroup", "win.layer-ungroup");
    arr->append("Clip / Release", "win.layer-clip");
    arr->append("Sort by Name", "win.layer-sort");
    auto l_look = section(layer);
    l_look->append("Remove Background", "win.remove-background");   // s087: a layer mask from a local model
    auto lm = submenu(l_look, "Layer Mask");   // s012
    auto lm_add = section(lm);
    lm_add->append("Reveal All", "win.mask-reveal-all");
    lm_add->append("Hide All", "win.mask-hide-all");
    lm_add->append("Reveal Selection", "win.mask-reveal-sel");
    lm_add->append("Hide Selection", "win.mask-hide-sel");
    auto lm_do = section(lm);
    lm_do->append("Paint the Mask / the Pixels", "win.mask-edit");
    lm_do->append("Disable / Enable", "win.mask-toggle");
    lm_do->append("Invert", "win.mask-invert");
    lm_do->append("Apply", "win.mask-apply");
    lm_do->append("Delete", "win.mask-delete");
    auto ls = submenu(l_look, "Layer Style");   // s019
    auto ls_fx = section(ls);
    ls_fx->append("Drop Shadow", "win.style-drop-shadow");
    ls_fx->append("Outer Glow", "win.style-outer-glow");
    ls_fx->append("Inner Shadow", "win.style-inner-shadow");
    ls_fx->append("Inner Glow", "win.style-inner-glow");   // s023
    ls_fx->append("Satin", "win.style-satin");   // s026
    ls_fx->append("Gradient Overlay", "win.style-gradient-overlay");   // s025
    ls_fx->append("Pattern Overlay", "win.style-pattern-overlay");   // s028 m4
    ls_fx->append("Bevel & Emboss", "win.style-bevel-emboss");   // s021
    ls_fx->append("Color Overlay", "win.style-colour-overlay");
    ls_fx->append("Stroke", "win.style-stroke");
    auto ls_do = section(ls);
    ls_do->append("Copy Layer Style", "win.style-copy");
    ls_do->append("Paste Layer Style", "win.style-paste");
    ls_do->append("Clear Layer Style", "win.style-clear");
    ls_do->append("Rasterize Layer Style", "win.style-rasterize");
    auto sl = submenu(l_look, "Smart Layer");   // s082
    sl->append("Convert to Smart Layer", "win.smart-convert");
    sl->append("Edit Contents", "win.smart-edit");   // s083
    sl->append("Replace Contents…", "win.smart-replace");
    sl->append("Update Modified Content", "win.smart-update");
    sl->append("Embed Linked", "win.smart-embed");
    sl->append("Rasterize", "win.smart-rasterize");
    auto l_end = section(layer);
    l_end->append("Rasterize Type", "win.text-rasterize");   // s046
    auto mg = submenu(l_end, "Merge");   // s096: merge and flatten
    mg->append("Merge Down", "win.layer-merge-down");
    mg->append("Merge Visible", "win.layer-merge-visible");
    mg->append("Stamp Visible", "win.layer-stamp-visible");
    mg->append("Flatten Image", "win.layer-flatten");

    // ── Filter (s014): on the pixels, for good (Photoshop's submenus) ──
    auto filt = submenu(work, "Filter");
    auto again = section(filt);
    again->append("Last Filter", "win.filter-last");
    again->append("Last Filter's Settings…", "win.filter-last-dialog");
    section(filt)->append("Liquify…", "win.liquify");   // s076
    auto groups = section(filt);
    for (const char* g : {"Blur", "Distort", "Noise", "Pixelate", "Render", "Sharpen", "Stylize", "Other"}) {
        auto gm = submenu(groups, g);
        for (const auto k : core::filter::kinds())
            if (core::filter::group(k) == g)
                gm->append(std::string(core::filter::label(k)) + "…", "win.filter-" + std::string(core::filter::key(k)));
    }

    // ── View: zoom, the workspace, the press check ──
    auto view = submenu(look, "View");
    auto v_zoom = section(view);
    v_zoom->append("Zoom In", "win.zoom-in");
    v_zoom->append("Zoom Out", "win.zoom-out");
    v_zoom->append("Fit on Screen", "win.zoom-fit");
    v_zoom->append("Actual Size (100%)", "win.zoom-actual");
    auto v_show = section(view);
    v_show->append("Hide / Show Panels", "win.toggle-panels");
    v_show->append("Rulers", "win.view-rulers");   // s031
    v_show->append("Show / Hide Path Outline", "win.path-outline");   // s035
    auto guides = submenu(v_show, "Guides");   // s032
    guides->append("Show / Hide Guides", "win.view-guides");
    guides->append("Lock / Unlock Guides", "win.guides-lock");
    guides->append("Snap On / Off", "win.guides-snap");
    guides->append("Clear Guides", "win.guides-clear");
    auto v_proof = section(view);   // s069: soft proofing
    v_proof->append("Proof Setup…", "win.proof-setup");
    v_proof->append("Proof Colors", "win.view-proof");
    v_proof->append("Gamut Warning", "win.view-gamut");

    // ── the app ──
    app->append("Find a Command", "win.command-palette");
    auto help = submenu(app, "Help");
    auto h_learn = section(help);
    h_learn->append("Keyboard Shortcuts", "win.shortcuts");
    h_learn->append("Open Demo", "win.open-demo");   // s009: the demo no longer opens at launch
    auto diag = submenu(section(help), "Diagnostics");
    diag->append("Dump registry", "win.dump-registry");
    diag->append("Slow job: Sort by Name (3 s)", "win.layer-sort-slow");
    section(help)->append("About Klimt", "win.about");
    app->append("Quit", "win.quit");
    return menu;
}

}  // namespace klimt
