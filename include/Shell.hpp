#pragma once
#include "widgets/Widgets.hpp"
#include "core/Document.hpp"   // the document (layer tree) + its journal
#include "core/Jobs.hpp"       // the worker pool, pumped by a Dispatcher
#include "core/Clipboard.hpp"  // s096: Cut / Copy / Paste
#include "core/File.hpp"       // s007: documents in and out of files
#include "core/Composite.hpp"  // s007: dirty tiles
#include "core/Profile.hpp"    // s069: the proof's press
#include "core/Paint.hpp"      // s008: the brush
#include "core/Move.hpp"       // s009: the Move tool
#include "core/Canvas.hpp"     // s009: Crop, Image / Canvas Size
#include "core/Transform.hpp"  // s011: Free Transform
#include "core/Liquify.hpp"    // s076: Liquify
#include "core/Snapshot.hpp"   // s077: History's snapshots
#include "core/Prefs.hpp"      // s014 m4: settings remembered between runs
#include "core/Tabs.hpp"       // s020: several documents in one window
#include "core/Fade.hpp"       // s020: Edit > Fade
#include "core/Paths.hpp"      // s035: paths
#include "core/Refine.hpp"     // s038: Refine to Edges, the Refine brush
#include "core/Text.hpp"       // s046: text layers
#include "CanvasView.hpp"
#include "RulerView.hpp"     // s031
#include "ContextStrip.hpp"
#include "EdgeTab.hpp"
#include "ChannelsPanel.hpp"   // s016: saved selections
#include "HistoryPanel.hpp"
#include "ActionsPanel.hpp"   // s084
#include "RawDialog.hpp"      // s085
#include "core/Commands.hpp"  // s090: the sweep walks the catalog
#include "LayersPanel.hpp"
#include "PropertiesPanel.hpp"
#include "StatusLine.hpp"
#include "ToolRail.hpp"

#include <gtkmm/applicationwindow.h>
#include <gtkmm/eventcontrollerkey.h>   // s046
#include <giomm/menu.h>
#include <giomm/simpleaction.h>
#include <glibmm/dispatcher.h>

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

// libadwaita's C types (s005: there is no C++ binding; the Shell holds its
// few Adw widgets as C pointers, owned by their GTK parents).
typedef struct _AdwOverlaySplitView AdwOverlaySplitView;
typedef struct _AdwToastOverlay AdwToastOverlay;
typedef struct _AdwToast AdwToast;
typedef struct _AdwWindowTitle AdwWindowTitle;
typedef struct _AdwTabView AdwTabView;   // s020
typedef struct _AdwTabBar AdwTabBar;
typedef struct _AdwTabPage AdwTabPage;

// ─────────────────────────────────────────────────────────────────────────────
// Shell -- the Klimt window (s005: the frame of docs/ui.md), AND the
// split-class exemplar.
//
//   +---------------------------------------------------------------+
//   | [K]          Untitled -- 8 layers        [<-][->][Export][=]   |  header
//   +----+--------------------------------------------+-------------+
//   |    | context strip (the tool's options)         | Properties  |
//   |rail+--------------------------------------------+-------------+
//   |    |   canvas (neutral surround)                | Layers |    |
//   |    |                                            | Channels   |
//   |    |                                            | History    |
//   +----+--------------------------------------------+-------------+
//   | 8 layers · 1 selected            [job ====  Cancel]      100% |  status
//   +---------------------------------------------------------------+
//
// Each region is its own class (ToolRail, ContextStrip, CanvasView,
// PropertiesPanel, LayersPanel, StatusLine); the Shell builds the frame,
// owns the document + journal + job pool, and wires them together.
//
// Split across TUs by CATEGORY OF CODE (CANON: "the header is the index"):
//   Zones    -- the frame, the dock, the menu.          src/Shell_zones.cpp
//   Bindings -- actions, the window's keys.              src/Shell_bindings.cpp
//   Handlers -- what a user action does (on_*).          src/Shell_handlers.cpp
//   Helpers  -- shared sync: labels, greying, jobs.      src/Shell_helpers.cpp
//   Files    -- New, Open, Save, Export, unsaved.        src/Shell_files.cpp (s007)
//   Select   -- shapes, the Select menu, Fill / Delete.  src/Shell_select.cpp (s008)
//   Paint    -- the Brush / Eraser stroke pipeline.      src/Shell_paint.cpp (s008)
//   Move     -- the Move tool's drag, the arrow nudges.  src/Shell_move.cpp (s009)
//   Canvas   -- Crop, Image Size, Canvas Size (jobs).    src/Shell_canvas.cpp (s009)
//   Transform-- Free Transform, flips, quarter turns.    src/Shell_transform.cpp (s011)
//   Liquify  -- Filter > Liquify, its brushes.          src/Shell_liquify.cpp (s076)
//   History  -- History's snapshots.                    src/Shell_history.cpp (s077)
//   Masks    -- the Layer Mask menu, the mask view.     src/Shell_masks.cpp (s012)
//   Tabs     -- document tabs: switch, close, the bar.  src/Shell_tabs.cpp (s020)
//   Fade     -- Edit > Fade: the dialog, its preview.   src/Shell_fade.cpp (s020)
//   Glue     -- the ctor + build_ui().                   src/Shell.cpp
//
// Finding things
//   "Where is the window laid out?"     -> Shell_zones.cpp    (build_shell)
//   "Where does Ctrl+Z / Tab / V go?"   -> Shell_bindings.cpp (the window's keys)
//   "Where does a layer verb go?"       -> LayersPanel (each one call into core::layers)
//   "Where is a job landed?"            -> Shell_helpers.cpp  (on_jobs_wake)
//   "Where does Ctrl+S go?"             -> Shell_files.cpp    (on_save)
// ─────────────────────────────────────────────────────────────────────────────
namespace klimt {

class AboutWindow;
class CommandPalette;
class NewDialog;
class NumberDialog;
class ClipDialog;   // s080
class MakePathDialog;   // s081
class ExportDialog;
class AdjustDialog;
class FilterDialog;
class FadeDialog;
class ColourRangeDialog;
class ShortcutsDialog;
class SizeDialog;
class ProfileDialog;   // s068
class ColourSettingsDialog;   // s070

class Shell : public Gtk::ApplicationWindow {
public:
    Shell();
    ~Shell() override;

    void build_ui();                             // category: glue
    void open_path(const std::string& path);     // category: files: open a file (the command line, Open)
    // s083: `hint` core::roundtrip::kComposixHint -- Composix's Edit Original: Save writes each back.
    void open_paths(const std::vector<std::string>& paths, const std::string& hint = {});   // category: files: s020 -- several, one tab each, in turn
    void start();                                // category: files: launched with no file -- the New dialog (s009)

private:
    // ── zones ──────────────────────────────────────────────────────────────
    void build_shell();                          // category: zone: header + rail | strip/canvas | dock + status
    Gtk::Widget& build_dock();                   // category: zone: Properties over Layers / Channels / History
    Glib::RefPtr<Gio::Menu> build_menu();        // category: zone: hamburger model

    // ── bindings ───────────────────────────────────────────────────────────
    void bind_actions();                         // category: bindings: actions + the window's keys

    // ── handlers ───────────────────────────────────────────────────────────
    void on_dump_registry();                     // category: handler: print the live widget tree
    void on_about();                             // category: handler: the About window
    void on_shortcuts();                         // category: handler: the keyboard reference
    void on_undo();                              // category: handler: Ctrl+Z / menu / button
    void on_redo();                              // category: handler: Ctrl+Shift+Z, Ctrl+Y / menu / button
    void on_sort(bool slow);                     // category: handler: Sort by Name -- a JOB
    void on_job_cancel();                        // category: handler: Cancel in the status line
    void on_tool(const std::string& id);         // category: handler: the rail or a tool key chose a tool
    void on_toggle_panels();                     // category: handler: Tab on the canvas
    void on_history_go(std::size_t position);    // category: handler: a History row -- walk the journal there
    void on_palette();                           // category: handler: Ctrl+K -- find a command
    void set_dock(bool open);                    // category: handler: the dock's edge tab / Tab
    void set_rail(bool open);                    // category: handler: the rail's edge tab / Tab

    // ── files (s007) ───────────────────────────────────────────────────────
    void on_new();                               // category: files: File > New (the dialog)
    void on_open();                              // category: files: File > Open (the file chooser)
    void on_place(bool linked);                  // category: files: s082 File > Place Embedded / Place Linked (the chooser)
    void place_path(const std::string& path, bool linked, const std::string& replace_id, const std::string& label);   // category: files: s082 read it (a job), then place / replace
    void on_smart(const std::string& verb);
    void on_copy(bool merged, bool cut);         // category: layers: s096 Copy (Ctrl+C), Copy Merged (Ctrl+Shift+C), Cut (Ctrl+X)
    void on_paste(bool in_place);                // category: layers: s096 Paste (Ctrl+V), Paste in Place (Ctrl+Shift+V)
    void paste_piece(const core::clipboard::Piece& p, bool in_place);   // category: layers: s096 the new layer, placed on a worker
    void on_merge(int how);                      // category: layers: s096 Merge Down / Visible, Flatten Image, Stamp Visible (core::merge::How)
    void check_links();                          // category: files: s082 a linked picture changed / gone -> the rows, Properties, one toast
    std::map<std::string, std::int64_t> m_link_said;   // s082: the stamps already told of (the file's path -> its stamp)      // category: layers: s082 Layer > Smart Layer > convert / rasterize / replace / update / embed
    void on_save();                              // category: files: Save -- Save As when never saved
    void on_save_as();                           // category: files: Save As (.klimt)
    void on_export();                            // category: files: Export (PNG / JPEG / TIFF)
    void export_asked(const std::string& chosen, formats::Kind kind, bool as_typed = false);   // s051: the chooser answered (its type picked)
    void export_to(const std::string& path, formats::Kind kind, const formats::WriteOptions& o);   // s050: after the dialog
    bool on_close_request() override;            // category: files: unsaved changes ask first
    void save_to(const std::string& path, std::function<void()> then = {});   // category: files: a save JOB
    core::file::Contents contents_now();         // category: files: s083 the live document, as a save takes it
    void save_back(std::function<void()> then = {});
    void save_into_owner(std::function<void()> then = {});
    void edit_contents(const core::Document::Id& id);   // category: files: s083 m3 Layer > Smart Layer > Edit Contents
    bool into_owner(std::uint64_t key, const pixel::TileMap& picture, std::int64_t stamp, std::uint64_t bytes);   // category: files: s083 m3 the picture into its smart layer (one step there)   // category: files: s083 m3 Edit Contents -- the picture back into its smart layer   // category: files: s083 Save of a tab Composix handed us -- its file, its format (a JOB)
    void mark_back(std::size_t tab, const std::string& file, formats::Kind kind, const std::string& from);   // category: files: s083 the tab saves back to `file`
    std::string back_line(std::size_t tab) const;   // category: files: s083 "From Composix -- Save writes photo.pdf (PDF)" ("" = none)
    void adopt(core::file::Contents c, const std::string& path, const std::string& name, const std::string& source = {});   // category: files: the document becomes c
    void ask_unsaved(const std::string& doing, std::function<void()> go);   // category: files: Save / Discard / Cancel
    bool dirty() const { return m_tabs.dirty(m_tabs.live()); }
    bool file_job_busy();                        // category: files: one open / save / export at a time
    void update_title();                         // category: files: the name, and a dot when unsaved

    // ── tabs (s020) ────────────────────────────────────────────────────────
    void build_tabs(Gtk::Box& into);             // category: tabs: the bar (over the strip) and its view
    bool doc_busy(bool say);                     // category: tabs: a job / stroke / preview on the live document?
    bool tab_reusable() const;                   // category: tabs: the live tab is empty and clean -- New / Open fill it
    bool new_tab();                              // category: tabs: an empty tab after the live one, shown
    bool show_tab(std::size_t i);                // category: tabs: tab i becomes the live document
    void after_switch();                         // category: tabs: everything that follows the document, again
    void remember_tab();                         // category: tabs: the live tab's view, kept while it is parked
    void close_tab(std::size_t i);               // category: tabs: Ctrl+W / the tab's x -- asks if unsaved
    void close_all_then(std::function<void()> done, std::set<std::uint64_t> answered = {});   // category: tabs: quitting -- each unsaved tab asks
    void sync_tabs();                            // category: tabs: the pages follow the model (titles, order, selection)
    void step_tab(int by);                       // category: tabs: Ctrl+Tab / Ctrl+Shift+Tab
    AdwTabPage* page_of(std::uint64_t key) const;   // category: tabs: the bar's page of a tab
    void copy_to_tab(std::uint64_t key, const std::vector<core::Document::Id>& ids);   // category: tabs: s022 -- layers into another tab (one step there)
    void sync_duplicate_to();
    void note_recent(const std::string& path);   // s054: opened / saved -> the front of Open Recent
    static std::string menu_short(const std::string& text, std::size_t most);   // category: files: s102 a name for a menu row, its middle cut to "most" characters
    void sync_recents();                         // s054: rebuild the Open Recent submenu                    // category: tabs: s022 -- Layer > Duplicate To lists the other tabs

    // ── selection (s008) ───────────────────────────────────────────────────
    void on_shape(const CanvasView::Shape& shape);   // category: select: a marquee / lasso finished
    void on_select_all();                        // category: select: Ctrl+A
    void on_deselect();                          // category: select: Ctrl+D
    void on_select_invert();                     // category: select: Ctrl+Shift+I
    void on_select_subject();
    void on_remove_background();
    void on_content_aware_fill();
    void object_select(const CanvasView::Shape& shape);
    void on_models();
    // ── s090: the regression sweep (Shell_sweep.cpp; KLIMT_SWEEP=1) ──────
    void start_sweep();                          // category: glue: s090 every palette command in turn, logged
    void start_sweep_run();
    void sweep_step();
    void sweep_setup();
    void sweep_open(std::function<void()> then);   // category: glue: s092 the demo, or KLIMT_SWEEP_FILE (a job) -- then `then`
    int m_open_waits = 0;
    std::string m_sweep_layer;
    std::vector<const core::Command*> m_sweep;
    std::size_t m_sweep_at = 0;
    std::uint64_t m_sweep_mark = 0;
    int m_sweep_failed = 0;
    // s091: KLIMT_SWEEP_OK=1 -- each dialog's OK pressed (not just closed);
    // the step it lands named, then undone.
    bool m_sweep_ok = false;
    bool m_sweep_pressed = false;
    int m_sweep_landed = 0;
    // s091: KLIMT_SWEEP=canvas (scripts/sweep_canvas.sh) -- the tools driven
    // on the canvas. The app says where to press (KLIMT_FINGERS, a file of
    // lines); the script's xdotool presses under Xvfb and acks.
public:   // s091: the scene table (Shell_sweep_canvas.cpp's file scope) builds these
    struct SweepBeat {
        enum class K { Tool, Variant, Action, Widget, Drag, Click, Key, Type, Shot, Row, RowDrag, Slide, Mark, RowButton } k;   // s092: Row, RowDrag, Slide -- the panels; s093: RowButton -- a button inside a row
        std::string s;                                   // tool / action / widget name / key / text
        int v = 0;                                       // variant / clicks / row (s092)
        std::vector<std::array<double, 2>> pts;          // image fractions (0..1)
        std::string mods;                                // "shift", "alt", "ctrl", "shift+alt"
    };
    // step: one is expected. s093: check -- what else must hold at the end
    // (the actions library, a dialog on show; canvas_check() reads it).
    struct SweepScene { std::string name; bool step; std::vector<SweepBeat> beats; std::string check = {}; };
private:
    void start_canvas_sweep();                   // category: glue: s091 every tool on the canvas, logged
    void start_canvas_run();
    void canvas_step();
    void canvas_beat();
    void canvas_cleanup();
    bool finger(const std::string& line);        // false: no fingers file
    bool widget_point(Gtk::Widget& w, double x, double y, double& wx, double& wy);
    Gtk::Widget* sweep_named(const std::string& name);   // s093: the registry, else the tree -- mapped only
    bool sweep_reveal(Gtk::Widget& w);           // s093: scrolled into its panel's view (true: it moved)
    std::string canvas_check(const std::string& what);   // s093: "" -- it holds; else what didn't
    std::vector<SweepScene> m_scenes;
    std::vector<core::actions::Action> m_sweep_actions;   // s093: the library as the sweep found it (put back after each scene)
    std::size_t m_sweep_actions_n = 0;
    bool m_revealing = false;
    bool m_sweep_toasts = false;                 // s093: toasts kept (m_toasts_up) for the canvas sweep to dismiss
    std::size_t m_scene_at = 0, m_beat_at = 0;
    int m_finger_n = 0, m_scene_bad = 0, m_canvas_waits = 0;
    std::uint64_t m_expect_mark = 0;               // s092: steps counted from here (a scene's setup before it)
    std::string m_fingers;
    int m_sweep_waits = 0;                      // category: select: s089 Edit > AI Models… -- what's in the folder   // category: select: s089 the Select tool's Object -- a box, a model (a job)                // category: select: s088 Edit > Content-Aware Fill -- LaMa through the selection, a new layer (a job)                 // category: select: s087 Layer > Remove Background -- a layer mask from the model (a job)                    // category: select: s086 Select > Subject -- a local model (libs/seg), a job
    void say_model_missing(const std::string& verb, const std::string& model_key, const std::string& words);   // category: select: s086 where the model goes, and from where
    void on_fill(bool foreground);               // category: select: Alt / Ctrl+Backspace
    void on_delete_selection();                  // category: select: Delete / Backspace on the canvas
    void run_pixel_job(const std::string& verb, bool fill, ToolRail::RGB colour);   // category: select: Fill / Delete as a job
    void queue_ants();                           // category: select: the outline follows the selection
    void on_feather();                           // category: select: Select > Feather (asks the radius)
    void on_modify(core::select::Modify k);      // category: select: Select > Modify > ... (asks; a job) (s011 m4)
    void on_pick(int x, int y, bool background); // category: select: the Eyedropper
    // s064: Levels / Curves' eyedroppers -- armed in Properties (1) or the
    // Image > Adjustments dialog (2): the Eyedropper's picks go there.
    void on_dropper(int source, core::adjust::Dropper d);
    int  m_dropper_src = 0;
    std::string m_dropper_prev_tool;    // the tool before arming switched to the Eyedropper
    void on_focal_point(int x, int y);            // category: filter: s039 m2 -- Lens Blur's Set Focal Point
    void filter_dialog_channels();                // category: filter: s041 m4 -- the channels, for Lens Blur's Source
    void with_colours(core::Filter& f) const;     // category: filter: s042 m3 -- Clouds' colours from the rail
    void filter_run_pixels(const core::Filter& f);   // category: filter: s043 m4 -- the job on the pixels (filter_run's tail)
    std::shared_ptr<const pixel::TileMap> displace_map(const core::Filter& f) const;   // category: filter: s043 m4 -- Displace's map layer
    void update_select_actions();                // category: select: grey Deselect when nothing is

    // ── paint (s008 m4) ────────────────────────────────────────────────────
    void on_stroke(CanvasView::StrokeAt at, core::select::Pt p, bool shift, double pressure);   // category: paint: the canvas's stroke
    void paint_pump();                           // category: paint: one job at a time; commit at the end

    // ── move (s009 m1) ─────────────────────────────────────────────────────
    void on_move(CanvasView::MoveAt at, int dx, int dy);   // category: move: the Move tool's drag
    void on_nudge(int dx, int dy);               // category: move: the arrow keys with the Move tool
    void move_pump();                            // category: move: one job at a time; commit at the end
    pixel::Px background_px() const;             // category: move: the background colour, the document's format

    // ── canvas (s009 m2) ───────────────────────────────────────────────────
    using CanvasPlan = std::function<std::optional<core::canvas::Reshape>(const core::canvas::Before&, core::Jobs::Token&)>;
    void run_canvas_job(const std::string& label, CanvasPlan plan);   // category: canvas: plan on a worker, land as one step
    void sync_crop_fields();   // s097: the strip's W / H / X / Y follow the canvas's box
    void on_crop_box(core::select::Pt a, core::select::Pt b);          // category: canvas: the Crop tool's box, committed
    void on_crop_selection();                    // category: canvas: Image > Crop to Selection
    void on_reveal_all();                        // category: canvas: Image > Reveal All (s010)
    void on_image_size();                        // category: canvas: Image > Image Size (the dialog)
    void on_profile_assign();                    // category: canvas: Image > Assign Profile (s068)
    void on_profile_convert();                   // category: canvas: Image > Convert to Profile (s068)
    void on_mode(pixel::Mode m);                 // category: canvas: Image > Mode -- a Convert to Klimt's profile for it (s068)
    void convert_to(const std::shared_ptr<const std::vector<std::uint8_t>>& icc, tint::Render r);
    void on_proof_setup();                       // category: view: View > Proof Setup… (s069)
    void on_proof_colours();                     // category: view: View > Proof Colors on / off (s069)
    void on_gamut_warning();                     // category: view: View > Gamut Warning on / off (s069)
    core::Proofing proofing() const;             // s069: what the tiles are shown through now
    const core::profile::Choice& proof_profile();   // s069: the press (from the prefs, once)
    void sync_proof();                           // s069: the View menu's check marks
    std::string monitor_connector();             // s071: the window's monitor ("DP-1"; "" unknown)
    void read_monitor_profile();                 // s071: its profile from colord, on a worker
    void apply_colour_settings();                // s070: the prefs' working spaces into tint; every tile again
    tint::Render conversion_render() const;      // s070: Colour Settings' intent / BPC
    tint::Render proof_render() const;           // s070: Proof Setup's
    void on_colour_settings();                   // category: canvas: Edit > Colour Settings… (s070)
    void on_canvas_size();                       // category: canvas: Image > Canvas Size (the dialog)

    // ── transform (s011 m2) ────────────────────────────────────────────────
    void on_liquify();                           // category: liquify: s076 -- Filter > Liquify (Ctrl+Shift+X)
    void on_liquify_dab(CanvasView::LiqAt at, core::select::Pt c, core::select::Pt motion, double pressure, bool alt);   // category: liquify
    void liquify_pump();                         // category: liquify: the preview, one job at a time
    void liquify_commit();                       // category: liquify: Enter / Apply -- one step
    void liquify_cancel();                       // category: liquify: Esc / Cancel -- nothing written
    void liquify_end();                          // category: liquify
        void show_transform_strip(bool on);          // category: transform: s073 -- the strip's Free Transform row, or the tool's back
    void on_free_transform() { on_transform_as(0); }   // category: transform: Ctrl+T -- the box on the canvas
    void on_transform_as(int kind);              // s099: Edit > Transform > Skew / Distort / ... -- the box, that kind already
    void on_xform_change(const std::array<double, 9>& m);
    void on_warp_change(const std::array<double, 32>& m);    // category: transform: s074 -- the mesh moved   // category: transform: the box moved
    void xform_pump();                           // category: transform: the preview, one job at a time
    void xform_commit();                         // category: transform: Enter -- the step, bicubic, on a worker
    void xform_cancel();                         // category: transform: Esc / Ctrl+Z -- nothing was written
    void xform_end();                            // category: transform: the mode is over
    bool xform_current(const core::xform::Plan& p) const;   // category: transform: the plan's pixels still there?
    void on_turn(core::xform::Turn t);           // category: transform: Image > Image Rotation (s011 m3)
    void on_rotate_canvas();                     // category: transform: Image > Image Rotation > Arbitrary (asks)
    void on_straighten(core::select::Pt a, core::select::Pt b);   // category: transform: the Crop tool's Straighten
    void run_xform(const std::string& label, std::function<core::xform::Affine(const pixel::Rect&)> map);   // category: transform: a flip / turn as a job

    // ── layer masks (s012 m3) ──────────────────────────────────────────────
    void on_mask_add(int from);                  // category: masks: Layer > Layer Mask > Reveal / Hide ... (-1: the panel's button)
    void on_mask_verb(const std::string& verb);  // category: masks: delete / apply / toggle / invert / edit
    void on_mask_view(const std::string& id);    // category: masks: Alt-click a chip -- the mask on the canvas
    float mask_hide_of(ToolRail::RGB c) const;   // category: masks: a colour as what it hides
    void on_gradient(core::select::Pt a, core::select::Pt b);   // category: masks: the Gradient tool's drag (a job) (s012 m4)

    // ── adjustments (s013) ─────────────────────────────────────────────────
    void on_adjust_new(core::AdjustKind k);      // category: adjust: Layer > New Adjustment Layer (and the panel's button)
    void on_adjust_apply(core::AdjustKind k);    // category: adjust: Image > Adjustments -- the dialog, then a job
    void on_auto(core::adjust::AutoMethod m);    // category: adjust: s078 -- Image > Auto Tone / Contrast / Color / White Balance, a job, one step
    // s014: the Filter menu (Shell_filter.cpp).
    // s015: retouching (Shell_paint.cpp).
    void on_clone_source(core::select::Pt p);    // category: paint: Alt- / Ctrl-click with the Clone Stamp
    void show_clone_marker();                    // category: paint: the source's crosshair follows m_clone
    void heal_finish();                          // category: paint: a Heal stroke's last dab landed -- heal it (a job)
    void on_quick_mask();                        // category: select: s016 -- Q: Quick Mask on / off (view state)
    void on_save_selection();                    // category: select: s016 -- Select > Save Selection (a channel)
    void update_channels();                      // category: select: s016 -- the Channels tab follows the document
    void on_filter_layer_new(core::FilterKind k);   // category: filter: s030 -- a new filter layer
    void on_define_pattern();                       // category: filter: s033 -- Edit > Define Pattern
    void show_tool_settings(const std::string& tool, Gtk::Widget& at, const Gdk::Rectangle* where);   // category: paint: s029 -- the settings popover
    void on_selection_stroke(const core::paint::Dab& p, bool erase, core::paint::Brush b, int smoothing);   // category: paint: s016 -- a Quick Mask stroke
    void on_patch(CanvasView::MoveAt at, int dx, int dy);   // category: paint: s016 -- Heal > Patch, the drag
    void patch_pump();                           // category: paint: one patch preview job at a time; the landing on release
    void on_filter(core::FilterKind k);          // category: filter: Filter > ... -- the dialog, then a job
    void on_filter_last(bool dialog);            // category: filter: Last Filter (Ctrl+F) / its settings (Ctrl+Alt+F)
    bool filter_layer_ok(const std::string& verb, bool may_be_empty = false);   // category: filter: the primary layer takes a filter? (toasts why not)
    void filter_run(const core::Filter& f);      // category: filter: on m_filter_target's pixels, a job; one step
    void filter_preview_soon();                  // category: filter: the preview, a moment after the last change
    void filter_preview_stop();                  // category: filter: drop the preview and its job
    void on_live_edit(const core::Document::Id& id, std::size_t i);
    void on_style(const std::string& verb);      // category: layer: s019 -- Layer > Layer Style   // category: filter: s018 -- a live filter's dialog
    void on_colour_range();                      // category: select: s024 -- Select > Color Range (the dialog)
    void on_channel_view(int k);                 // category: select: s026 -- a colour channel alone, as grey (-1: the picture)
    void on_colour_load(int k, int op);          // category: select: s026 -- a colour channel as the selection (a job)
    void on_colour_dup(int k);                   // category: select: s026 -- a colour channel as a saved channel (a job)
    int                m_channel_view = -1;      // s026: the colour channel the canvas shows alone (-1: the picture)
    void range_preview_soon();                   // category: select: its preview, a moment after the last change
    void range_run();                            // category: select: OK -- a job, ONE step
    void on_fade();                              // category: fade: s020 -- Edit > Fade (the dialog)
    void fade_preview_soon();                    // category: fade: the preview, a moment after the last change
    void fade_preview_stop();                    // category: fade: drop the preview and its job
    void fade_run();                             // category: fade: OK -- a job, ONE step
    void on_histogram(const core::Document::Id& id);   // category: adjust: what's below an adjustment layer, counted (a job)
    // s056 (WEAKNESSES 32): the histogram follows edits below its layer --
    // after a quiet moment, and only when what's below changed.
    void histogram_soon();
    sigc::connection m_hist_soon;
    core::Document::Id m_hist_for;   // the layer the last count was for
    core::Layers m_hist_key;         // and what was below it then (histogram_key)
    core::Image m_hist_image;
    unsigned m_hist_gen = 0;         // a landing older than the newest count is dropped

    // ── helpers ────────────────────────────────────────────────────────────
    void load_demo();                             // category: helper: a demo document, LOADED (not undoable)
    void open_demo();                             // category: files: Help > Open Demo (asks about unsaved changes)
    bool has_image() const { return m_doc.image().width > 0 && m_doc.image().height > 0; }
    void on_selection();                          // category: helper: the Layers selection moved -> Properties, actions, status
    void update_layer_actions();                  // category: helper: grey the layer verbs by the selection
    void update_undo_ui();                        // category: helper: Undo / Redo say what they would do
    void update_summary();                        // category: helper: the title's subtitle + the status line
    void toast(const std::string& text, bool offer_undo = false);   // category: helper: an Adw toast
    core::Jobs::Id start_job(const std::string& label, core::Jobs::Work work);   // category: helper: submit + follow
    void on_jobs_wake();                          // category: helper: (UI thread) land finished jobs
    bool poll_jobs();                             // category: helper: the status line follows progress
    void queue_render();                          // category: helper: the document changed -> composite it (a job)
    bool focus_is_text() const;                   // category: helper: the keyboard is in a text box

    // ── the header ─────────────────────────────────────────────────────────
    widgets::Button     m_logo_button;
    widgets::MenuButton m_menu_button;
    widgets::Button     m_undo_button;
    widgets::Button     m_redo_button;
    widgets::Button     m_open_button;         // s007
    AdwWindowTitle*     m_title = nullptr;     // "Untitled" / "8 layers"

    // ── the document. Declaration order matters: the store, the journal that
    // holds a reference to it, then the panels that hold both.
    core::Document     m_doc;
    core::DocJournal   m_journal{m_doc};
    core::Tabs         m_tabs{m_doc, m_journal};   // s020: the live pair + the parked tabs
    LayersPanel        m_layers{m_doc, m_journal};
    PropertiesPanel    m_properties{m_doc, m_journal};
    HistoryPanel       m_history{m_journal};
    ChannelsPanel      m_channels;                 // s016
    ActionsPanel       m_actions_panel;            // s084

    // ── the regions ────────────────────────────────────────────────────────
    ToolRail           m_rail;
    ContextStrip       m_strip;
    CanvasView         m_canvas;
    StatusLine         m_status;
    widgets::Box       m_outer;                // vertical: split view, status
    widgets::Box       m_body;                 // horizontal: rail, centre
    widgets::Box       m_centre;               // vertical: strip, canvas
    // s031: the rulers round the canvas, and their corner.
    std::unique_ptr<RulerView> m_hruler, m_vruler;
    RulerCorner        m_ruler_corner;
    void update_rulers();                      // category: canvas: s031 -- their numbers from the document
    void show_rulers(bool on);                 // category: canvas: s031 -- View > Rulers
    void update_guides();                      // category: canvas: s032 -- the canvas's guides from the document
    // s035: PATHS (Shell_paths.cpp).
    void update_paths();                       // category: canvas: s035 -- the active path on the canvas
    void on_path_edit(const core::path::Path& p, const std::string& label);   // category: paths: the Pen's gesture lands (one step)
    void on_layer_load_selection(const std::string& id, int op, bool mask);   // s099: Ctrl-click a layer's icon / mask chip
    void on_path_selection(core::select::Op op);   // category: paths: Ctrl+Enter -- the active path as the selection
    void on_path_make_work();                  // category: paths: Make Path from Selection -- a new path layer (a job)
    void on_clipping_path();                   // category: paths: s080 Select > Clipping Path... (asks which path, the flatness)
    void on_make_path_dialog();                // category: paths: s081 Select > Make Path... (source, tolerance, the anchor count)
    void on_path_from_layer(core::paths::Source source);   // category: paths: s081 the picked layer's mask / transparency
    void make_path(core::paths::Source source, const std::string& id, double tolerance);   // category: paths: s081 trace it (a job) -> a path layer
    void on_path_stroke(const core::path::Stroke& st);   // category: paths: an Isolate stroke painted on the canvas (s037)
    void on_path_isolate(const std::string& id, double band, double soft);   // category: paths: Isolate -- the figure the path goes round (a job)
    std::string path_layer() const;
    void show_path_outline(bool on);           // category: paths: the picked path layer's outline (Ctrl+Shift+H, its node icon) -- the effect stays
    void toggle_path_outline(const std::string& id);   // category: paths: a path layer's node icon
    std::set<std::string> m_outlines_off;      // path layers whose outline is hidden (view state)            // category: paths: the picked layer when it's a path layer, else ""
    std::uint64_t m_path_job = 0;
    // s038: REFINE (Shell_refine.cpp) -- a rough selection (or path) snapped to
    // the figure's edge; the Refine brush's strokes on top. docs/selection.md.
    void on_refine_edges();                    // category: select: Select > Refine to Edges -- the selection (or the picked path) to the figure's edge (a job)
    void on_refine_stroke(const core::path::Stroke& st);   // category: select: the Refine brush -- a stroke adds (Alt: takes away), the cut again (a job)
    void run_refine(const std::string& label); // category: helper: the session's cut, landing as ONE step
    core::refine::Session m_refine;
    std::uint64_t m_refine_job = 0;
    widgets::Box       m_dock;                 // vertical: properties, stack switcher, stack
    widgets::Stack     m_dock_stack;           // Layers / Channels / History
    Gtk::Widget*       m_strip_box = nullptr;  // the strip's frame (Tab hides it); managed
    AdwOverlaySplitView* m_split = nullptr;    // content | dock (collapsible)
    AdwToastOverlay*     m_toasts = nullptr;
    std::vector<AdwToast*> m_toasts_up;            // s093: the sweep dismisses what's still up between scenes (refs held)
    bool               m_panels = true;        // Tab hides rail, strip and dock
    // The hiding tabs (s006): click hides / shows; the dock's drag sizes it.
    EdgeTab            m_rail_tab{"shell.rail_tab", EdgeTab::Side::Left, false};
    EdgeTab            m_dock_tab{"shell.dock_tab", EdgeTab::Side::Right, true};
    int                m_dock_width = 340;     // view state; the drag sets it
    int                m_drag_from = 340;

    Glib::RefPtr<Gio::Menu>         m_edit_menu;   // Undo / Redo items, re-labelled live
    Glib::RefPtr<Gio::SimpleAction> m_act_undo, m_act_redo;
    std::map<std::string, Glib::RefPtr<Gio::SimpleAction>> m_layer_acts;   // "layer-new" -> action

    std::unique_ptr<AboutWindow>     m_about;
    std::unique_ptr<ShortcutsDialog> m_shortcuts;
    std::unique_ptr<CommandPalette>  m_palette;   // same lifetime stone as About
    std::unique_ptr<NewDialog>       m_new;       // s007: same again
    std::unique_ptr<NumberDialog>    m_feather;   // s008
    std::unique_ptr<ClipDialog>      m_clip_dialog;   // s080
    std::unique_ptr<MakePathDialog>  m_make_path_dialog;   // s081
    std::uint64_t                    m_path_count_job = 0;  // s081: the dialog's anchor count
    std::unique_ptr<ExportDialog>    m_export_dialog;               // s050: after Export's file name
    std::unique_ptr<SizeDialog>      m_image_size, m_canvas_size;   // s009
    std::unique_ptr<ProfileDialog>   m_profile_assign, m_profile_convert;   // s068
    std::unique_ptr<ProfileDialog>   m_proof_setup;                          // s069
    std::unique_ptr<ColourSettingsDialog> m_colour_settings;                 // s070
    std::string m_monitor_connector, m_monitor_name = "sRGB (not read yet)";   // s071
    bool        m_monitor_asked = false;
    Glib::RefPtr<Gio::SimpleAction>  m_proof_act, m_gamut_act;              // s069: stateful (checked)
    std::unique_ptr<NumberDialog>    m_rotate_dialog;               // s011
    std::map<int, std::unique_ptr<NumberDialog>> m_modify_dialogs;  // s011 m4: one per Modify kind
    std::unique_ptr<AdjustDialog>    m_adjust_dialog;               // s013: Image > Adjustments
    std::unique_ptr<FilterDialog>    m_filter_dialog;               // s014: the Filter menu
    std::unique_ptr<FadeDialog>      m_fade_dialog;                 // s020: Edit > Fade
    std::unique_ptr<ColourRangeDialog> m_range_dialog;              // s024: Select > Color Range
    std::shared_ptr<const pixel::TileMap> m_range_preview;          // its preview, shown as Quick Mask's red
    sigc::connection            m_range_soon;
    core::Jobs::Id              m_range_job = 0;

    // ── the file (s007) ────────────────────────────────────────────────────
    // s020: the live tab's file (the .klimt it saves to, its name, its saved
    // mark) lives in m_tabs.live_info(); these name it.
    std::string&       path_() { return m_tabs.live_info().path; }

    std::shared_ptr<core::ReduceCache> m_reduce;   // s046: the view pyramid's reduced layers
    // ── text (s046) ── src/Shell_text.cpp ──────────────────────────────────
    // The Text tool. A VISIT is one step: the journal's gesture opens when
    // the editing starts (a click on type, or a new point / box) and closes
    // when it ends (Esc, Ctrl+Enter, a click away, another tool or layer,
    // Undo, a save, a tab switch). Keys reach the type through an input
    // method (dead keys, compose, CJK) while a visit is open, and only then.
    void on_text(CanvasView::TextAt at, double x, double y, bool shift);   // category: text: the tool's press / drag / release
    void text_open(const std::string& id, bool made);   // category: text: a visit starts on this layer
    void text_close();                                  // category: text: the visit ends -- one step, or nothing
    bool text_key(guint keyval, Gdk::ModifierType state);   // category: text: the editor's keys (false: not ours)
    void text_insert(const std::string& s);             // category: text: typed / pasted text replaces the selection
    void text_erase(int a, int b);                      // category: text: [a, b) out
    void text_show();                                   // category: text: the overlay -- frame, selection, caret
    void on_text_style(const std::string& what);        // category: text: the strip changed -> the type it applies to
    void text_follow();                                 // category: text: the strip shows the edited / picked type
    std::string text_hit(double x, double y) const;     // category: text: the topmost shown type whose frame holds the point
    void text_ime(bool on);                             // category: text: the input method attached / detached
    struct TextEdit {
        bool        on = false;
        std::string id;                   // the layer
        bool        made = false;         // made in this visit (empty at the end: nothing kept)
        int         caret = 0, anchor = 0;   // byte indices; the selection is [min, max)
        bool        blink = true;
        bool        selecting = false;    // a drag over the type
        bool        pressing = false;     // a press that may become a new point / box
        bool        boxing = false;
        double      px = 0, py = 0;       // the press, image px
        std::int64_t last_ms = 0;         // double / triple click
        int          clicks = 0;
        int          handle = -1;         // s047: a box handle being dragged (0 TL .. 7 L)
        text::Spec   hspec;               // the Spec at its press
        bool         hshift = false;      // s048: Shift at the press (a corner scales freely)
    };
    std::vector<CanvasView::Cross> text_handles(const text::Spec& s) const;   // category: text: s047
    int  text_handle_at(const text::Spec& s, double x, double y) const;     // category: text: -1 none
    void text_accels(bool visiting);                                        // category: text: s048 -- lend Ctrl+= to the type
    TextEdit         m_te;
    sigc::connection m_te_blink;
    GtkIMContext*    m_im = nullptr;               // a GtkIMMulticontext (gtkmm doesn't wrap it)
    Glib::RefPtr<Gtk::EventControllerKey> m_te_keys;
    std::string&       name_() { return m_tabs.live_info().name; }
    std::string        m_folder;               // where the last chooser was (view state)
    core::Jobs::Id     m_file_job = 0;         // the open / save / export in flight
    std::vector<std::string> m_open_queue;     // s020: files still to open (the command line, a second launch)
    std::map<std::string, std::string> m_open_hint;   // s083: a queued file's open hint ("composix")
    void open_next();                          // category: files: the queue's next, once no file job runs
    void place_paths(const std::vector<std::string>& paths);   // category: files: s022 -- files dropped on the canvas: layers here
    void build_file_drops();                   // category: files: s022 -- drops from the file manager
    void save_session();                       // category: files: s023 -- the open tabs, for next time
    bool restore_session();                    // category: files: s023 -- started with no file: last time's tabs
    std::string        m_restore_front;        // s023: the tab to bring to the front once the queue is done

    // ── the stroke in progress (s008 m4) ───────────────────────────────────
    struct Stroke {
        bool                active = false, ending = false;
        core::Document::Id  id;
        core::paint::Brush  brush;
        std::shared_ptr<const pixel::TileMap> original, current, cov, mask;
        std::vector<core::paint::Dab> pending;      // dabs not yet painted
        core::paint::Dab    last;
        core::paint::Smoother smoother;             // s012: the stabiliser (Smoothing)
        core::paint::Jitter jitter;                 // s028: the dynamics' dice, one per stroke
        std::shared_ptr<const pixel::TileMap> tint; // s028 m2: Color Dynamics -- the stroke's own colours
        bool                on_mask = false;        // s012: painting the layer's mask
        bool                on_selection = false;   // s016: Quick Mask -- painting the selection
        bool                on_filter_mask = false; // s018 m4: painting the layer's filter mask
        std::shared_ptr<core::paint::SmudgeCarry> smudge;   // s017: a Smudge stroke's finger (its jobs run in turn)
        double              carry = 0;
        core::Jobs::Id      job = 0;
        core::Jobs::Id      source_job = 0;          // s015: All Layers -- the flattened source, before any dab
        // s015 m4: a Heal stroke -- healed when the last dab lands, from `ref`
        // (the layer as it began, or the flattened picture), with `heal_brush`
        // (the stroke's own options; Spot shows a grey trail meanwhile).
        bool                heal = false, spot = false;
        std::shared_ptr<const pixel::TileMap> ref;
        core::paint::Brush  heal_brush;
    };
    Stroke             m_stroke;
    core::paint::CloneSource m_clone;               // s015: where the Clone Stamp takes from
    // s016: the Patch drag -- the selection healed from where it's dragged to,
    // previewed (m_preview) one job at a time; release lands the last one.
    struct Patch {
        bool                active = false, ending = false, alpha_lock = false;
        core::Document::Id  id;
        std::shared_ptr<const pixel::TileMap> expect, original, ref, sel, result;   // expect: the layer's pixels at the press
        int                 want_x = 0, want_y = 0, done_x = 0, done_y = 0;
        core::Jobs::Id      job = 0, ref_job = 0;
    };
    Patch              m_patch;
    // s016: Quick Mask -- the Brush and Eraser paint the selection; the
    // unselected shows red. View state, not a step.
    bool               m_quick_mask = false;
    std::shared_ptr<const pixel::TileMap> m_shown_qm;   // the selection the red was drawn from
    bool               m_shown_qm_on = false;
    core::Proofing     m_shown_proof;       // s069: what the tiles on screen were proofed through
    bool               m_proof = false, m_gamut = false;   // s069: this tab's Proof Colors / Gamut Warning
    std::optional<core::profile::Choice> m_proof_choice;   // s069: View > Proof Setup's press (read once)
    bool refine_overlay() const;   // s039 m3: the Refine brush's overlay is showing
    core::select::Pt   m_stroke_last;              // Shift-click draws from here
    core::Document::Id m_stroke_last_id;
    bool               m_stroke_last_valid = false;

    // ── the move in progress (s009 m1): a drag (a gesture) or a nudge ───────
    struct Move {
        bool                active = false, ending = false, gesture = false;
        std::shared_ptr<const core::move::Plan> plan;
        int                 want_x = 0, want_y = 0;   // the offset asked for
        int                 done_x = 0, done_y = 0;   // the offset the layers hold
        core::Jobs::Id      job = 0;
    };
    Move               m_move;
    struct Nudges {                                    // a run of arrow presses
        std::shared_ptr<const core::move::Plan> plan;
        std::vector<core::Document::Id> sel;
        std::map<core::Document::Id, std::shared_ptr<const pixel::TileMap>> landed;
        std::map<core::Document::Id, std::shared_ptr<const pixel::TileMap>> landed_masks;   // s058: the masks it moves
        std::shared_ptr<const pixel::TileMap> mask;
        int x = 0, y = 0;
    };
    Nudges             m_nudge;

    // ── Free Transform in progress (s011 m2) ───────────────────────────────
    struct Xform {
        bool                active = false, planning = false, committing = false, has_done = false;
        std::shared_ptr<const core::xform::Plan> plan;
        core::xform::Projective want, done;   // s073: projective (Skew, Distort, Perspective)
        bool                warp = false;         // s074: the box became a mesh -- wmesh rules
        core::xform::Mesh   wmesh;
        unsigned            gen = 0, done_gen = 0;   // s074: each change of the box / mesh; the preview's
        bool                presetting = false;   // s075: a Style is setting the mesh (not a drag)
        core::Jobs::Id      job = 0;
    };
    Xform              m_xform;
    // ── Liquify in progress (s076) ─────────────────────────────────────────
    struct Liq {
        bool active = false, committing = false;
        core::Document::Id id;
        std::shared_ptr<const pixel::TileMap> original;   // what the layer held at the start
        core::liquify::Field field;
        unsigned gen = 0, done_gen = 0;
        core::Jobs::Id job = 0;
    };
    Liq                m_liq;
    // ── History's snapshots (s077), per document tab (its key) ─────────────
    std::map<std::uint64_t, std::vector<core::snapshot::Snapshot>> m_snapshots;
    std::vector<core::snapshot::Snapshot>& live_snapshots() { return m_snapshots[m_tabs.live_info().key]; }
    void on_snapshot(HistoryPanel::Snap what, std::size_t i);
    // ── s084: actions and batch (Shell_actions.cpp) ───────────────────────
    std::vector<core::actions::Action> m_actions;   // the library (~/.config/klimt/actions.json)
    std::string m_actions_file;
    int  m_recording = -1;                          // the action being recorded (-1: none)
    std::vector<std::pair<std::size_t, core::Document::Id>> m_rec_made;   // an act -> the adjustment / filter layer it made (retuned)
    bool m_action_playing = false;
    void build_actions();                        // category: actions: the library, the panel's wiring
    void rec(core::actions::Act a, const core::Document::Id& made = {});   // category: actions: recording? -- the act joins the action
    int  m_rec_at = -1;                             // s096: where recorded steps go in (-1: the end)
    std::unique_ptr<AdjustDialog> m_step_adjust;    // s096: a step's adjustment, edited in the Actions tab
    std::unique_ptr<FilterDialog> m_step_filter;    // s096: a step's filter, edited
    void edit_step(int action, int step);        // category: actions: s096 a step's settings in their dialog
    void shift_made(int at, int by);             // category: actions: s096 the recorded-layer refs at / after `at` shift
    void rec_retune();                           // category: actions: the layers recorded acts made -- their settings now
    void on_actions(ActionsPanel::Do d, int action, int step, const std::string& text);   // category: actions: the panel asked
    void play_action(std::size_t action, std::size_t from);   // category: actions: a JOB -- played on a copy, ONE step lands
    void sync_actions();                         // category: actions: the panel and the actions' greying
    void save_actions();                         // category: actions: the library to its file
    void on_batch();
    // ── s085: camera RAW -- the Develop dialog (Shell_files.cpp) ──────────
    std::unique_ptr<RawDialog> m_raw_dialog;
    core::Jobs::Id m_raw_job = 0;
    sigc::connection m_raw_soon;
    void ask_raw(const std::string& path);       // category: files: s085 File > Open of a RAW -- Develop first
    void raw_preview_soon(const core::raw::Develop& d);   // category: files: s085 a half-size develop, on a worker, for the dialog                             // category: actions: File > Automate > Batch… (the dialog, then a job)   // category: history: s077 -- take, go back to, delete
    void update_snapshots();                                     // category: history: s077 -- the panel follows the live tab
    // What the render shows in place of a layer's pixels (the preview).
    std::map<core::Document::Id, std::shared_ptr<const pixel::TileMap>> m_preview;
    std::string        m_mask_view;              // s012: the layer whose mask the canvas shows ("" : the image)
    // s013: Image > Adjustments' live preview -- the adjustment shown on the
    // layer it will change (a stand-in adjustment layer clipped to it).
    core::Document::Id m_adjust_target;
    std::optional<core::Adjust> m_adjust_preview;
    // s060 (WEAKNESSES 33): the exact preview -- the target's pixels through
    // adjust::applied, made on a worker for settings `a`, from pixels `was`,
    // through selection `sel`; shown while all three still hold. OK lands it.
    struct AdjustExact {
        core::Adjust a;
        std::shared_ptr<const pixel::TileMap> was, sel, px;
    };
    AdjustExact        m_adjust_exact;
    sigc::connection   m_adjust_soon;
    core::Jobs::Id     m_adjust_job = 0;
    void adjust_run(const core::Adjust& a);   // OK, or Invert at once: the target's pixels, one step
    void adjust_preview_soon();
    void adjust_preview_stop();
    // s014: the Filter menu -- its layer, the last one run (Ctrl+F), the
    // preview's pending timer and job.
    core::Document::Id          m_filter_target;
    std::optional<core::Filter> m_last_filter;
    sigc::connection            m_filter_soon;
    core::Jobs::Id              m_filter_job = 0;
    std::uint32_t               m_filter_seed = 0;
    bool                        m_filter_live = false;
    std::optional<core::clipboard::Piece> m_clip;     // s096: what Klimt last put on the clipboard (full depth, where it came from)
    std::optional<core::Styles> m_style_clip;            // s019: Copy Layer Style   // s018: the dialog's Live box, remembered
    std::optional<std::size_t>  m_filter_edit;           // s018: the live filter the dialog edits
    core::Jobs::Id              m_filter_landing = 0;   // OK's job: the preview stays until it lands
    // s020: Edit > Fade -- what it fades, the preview's timer and job, OK's job.
    std::optional<core::fade::Source> m_fade_src;
    sigc::connection            m_fade_soon;
    core::Jobs::Id              m_fade_job = 0, m_fade_landing = 0;
    Glib::RefPtr<Gio::SimpleAction> m_act_fade;
    // s014 m4: the app's settings (~/.config/klimt/prefs.json); saved a moment
    // after a change (the divider dragged).
    core::Prefs                 m_prefs;
    std::string                 m_prefs_file;
    sigc::connection            m_prefs_soon;

    // ── the tabs (s020) ────────────────────────────────────────────────────
    AdwTabView*        m_tab_view = nullptr;     // pages with empty children: the bar's model
    AdwTabBar*         m_tab_bar = nullptr;
    bool               m_tab_sync = false;       // the pages are being set from the model
    std::map<std::uint64_t, AdwTabPage*> m_pages;   // a tab's key -> its page
    Glib::RefPtr<Gio::Menu> m_dup_to_menu;          // s022: Layer > Duplicate To > the other tabs
    // s054: File > Open Recent -- core::Recents, kept in ~/.config/klimt/recent.json.
    Glib::RefPtr<Gio::Menu> m_recent_menu;
    std::vector<std::string> m_recents;
    std::string             m_recents_file;
    struct TabView {                             // what a parked tab keeps of the window
        CanvasView::View view;
        std::vector<core::Document::Id> selection;
        std::string      mask_view;
        bool             quick_mask = false;
        bool             proof = false, gamut = false;   // s069: View > Proof Colors / Gamut Warning
        core::paint::CloneSource clone;
        core::refine::Session refine;           // s040: the Refine brush's session (53)
        bool             known = false;
    };
    std::map<std::uint64_t, TabView> m_tab_views;

    // ── the ants (s008) ────────────────────────────────────────────────────
    std::shared_ptr<const pixel::TileMap> m_ants_for;   // the mask the canvas's ants are of
    bool               m_ants_known = false;
    int                m_ants_level = -1;   // s049: the zoom level the canvas's ants are traced at
    bool               m_ants_queued = false;
    core::Jobs::Id     m_ants_job = 0;
    bool               m_closing = false;      // a close already confirmed (or saved)

    // THE UI NEVER WAITS, wired. Declared LAST so the pool is destroyed FIRST:
    // it cancels and joins its workers while the dispatcher and document live.
    std::vector<core::Jobs::Id> m_job_ids;     // jobs submitted and not yet over
    // s007 m4: the composite on screen is per tile. m_shown is the snapshot
    // the canvas's tiles are (or are being) made from; m_dirty the tiles not
    // yet landed since it changed. Render jobs are silent (not in the status
    // line), in batches so a big image fills in as it's made.
    std::vector<core::Jobs::Id> m_renders;     // the batches in flight
    core::Layers          m_shown;
    core::Image           m_shown_image;
    core::TileSet         m_dirty;
    bool                  m_render_queued = false;
    sigc::connection      m_job_poll;
    Glib::Dispatcher      m_jobs_wake;
    core::Jobs            m_jobs;
};

}  // namespace klimt
