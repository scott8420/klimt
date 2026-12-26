// CanvasView_draw.cpp -- what the canvas puts on screen.
//
// Until now this was one Cairo drawing the size of the window, made again for
// every step of the ants and every move of the pointer: the checkerboard and
// each tile rescaled in software, 6 million pixels on a 2x screen. Zoomed in,
// the picture fills the window, so that is where it dragged.
//
// Now it is a stack of render nodes, and GTK repaints only what changed:
//   * THE PICTURE: the pixels in view, unscaled, copied into ONE texture that
//     the graphics card scales. Kept until the pixels or the view change; it
//     has a margin, so a short pan reuses it. Zoomed in, few pixels are in
//     view, so it is small. One texture has no tile seams (s030, s100).
//   * THE ANTS and the lasso being drawn: small blocks along the line only.
//   * The brush ring and the like: just the box they fill.
//   * Crop, transform, text, guides: Cairo over the window, while in use.
#include "CanvasView.hpp"

#include <gdkmm/texture.h>
#include <glibmm/main.h>
#include <gtkmm/snapshot.h>
#include <pangomm/layout.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>

namespace klimt {

namespace {
constexpr int kTile = 256;
constexpr int kBlock = 128;    // a block of ants, screen px
constexpr int kMargin = 64;    // the texture's spare edge, its own px

graphene_rect_t rect(double x, double y, double w, double h) {
    graphene_rect_t r;
    graphene_rect_init(&r, static_cast<float>(x), static_cast<float>(y), static_cast<float>(w), static_cast<float>(h));
    return r;
}
Cairo::RefPtr<Cairo::Context> cairo(GtkSnapshot* s, const graphene_rect_t& r) {
    return Cairo::make_refptr_for_instance(new Cairo::Context(gtk_snapshot_append_cairo(s, &r), true));
}
void fill(GtkSnapshot* s, const graphene_rect_t& r, float grey, float alpha = 1) {
    const GdkRGBA c{grey, grey, grey, alpha};
    gtk_snapshot_append_color(s, &c, &r);
}
Glib::RefPtr<Gdk::Texture> texture(int w, int h, const std::vector<std::uint32_t>& px) {
    GBytes* b = g_bytes_new(px.data(), px.size() * 4);
    GdkTexture* t = gdk_memory_texture_new(w, h, GDK_MEMORY_DEFAULT, b, static_cast<gsize>(w) * 4);   // Cairo's ARGB32
    g_bytes_unref(b);
    return Glib::wrap(t);
}
}  // namespace

void CanvasView::snapshot_vfunc(const Glib::RefPtr<Gtk::Snapshot>& snapshot) {
    GtkSnapshot* s = snapshot->gobj();
    const int w = get_width(), h = get_height();
    if (w <= 0 || h <= 0) return;
    if (w != m_vw || h != m_vh) layout(w, h);
    const auto window = rect(0, 0, w, h);
    gtk_snapshot_push_clip(s, &window);
    draw_all(s, w, h);
    gtk_snapshot_pop(s);
}

void CanvasView::draw_all(GtkSnapshot* s, int w, int h) {
    const auto window = rect(0, 0, w, h);
    // The surround: neutral (R = G = B), darker under a dark UI.
    fill(s, window, m_dark ? 0.22f : 0.62f);
    if (m_iw <= 0 || m_ih <= 0) {
        // s009: no image yet -- say how to get one.
        auto cr = cairo(s, window);
        auto layout = create_pango_layout("No image\nFile > New (Ctrl+N)  ·  Open (Ctrl+O)");
        layout->set_alignment(Pango::Alignment::CENTER);
        int tw = 0, th = 0;
        layout->get_pixel_size(tw, th);
        cr->set_source_rgba(m_dark ? 1 : 0, m_dark ? 1 : 0, m_dark ? 1 : 0, 0.45);
        cr->move_to((w - tw) / 2.0, (h - th) / 2.0);
        layout->show_in_cairo_context(cr);
        return;
    }
    if (!draw_sheet(s, w, h)) return;

    if (hints_shown() || path_shown()) {
        auto cr = cairo(s, window);
        draw_hints(cr);   // s037: Isolate's strokes, under the outline
        draw_path(cr);    // s035 -- under the ants, so a path loaded as the selection still shows its ants
    }
    draw_ants(s, w, h);
    draw_rubber(s, w, h);
    if (m_text_ov.on || m_crop || m_xf.on || m_line || m_cross || m_guide_preview || (m_zoom_box && m_zoom_box_shown) ||
        (m_show_guides && !m_guides.empty()))
        draw_tools(cairo(s, window), w, h);
    draw_pointer(s);

    tell_zoom();
    // s031: the rulers follow the view -- told at idle, not inside the draw.
    if (m_on_view && (m_zoom != m_told_vz || m_cx != m_told_cx || m_cy != m_told_cy || w != m_told_vw || h != m_told_vh)) {
        m_told_vz = m_zoom; m_told_cx = m_cx; m_told_cy = m_cy; m_told_vw = w; m_told_vh = h;
        Glib::signal_idle().connect_once([this] { if (m_on_view) m_on_view(); });
    }
}

// The picture on its checkerboard, with its soft edge. False: none in view.
bool CanvasView::draw_sheet(GtkSnapshot* s, int w, int h) {
    const double x0 = std::round(to_screen_x(0)), y0 = std::round(to_screen_y(0));
    const double x1 = std::round(to_screen_x(m_iw)), y1 = std::round(to_screen_y(m_ih));
    if (x1 - x0 < 1 || y1 - y0 < 1) return false;
    const double vx0 = std::max(0.0, x0), vy0 = std::max(0.0, y0);
    const double vx1 = std::min<double>(w, x1), vy1 = std::min<double>(h, y1);
    if (vx1 <= vx0 || vy1 <= vy0) return false;

    // A soft edge: a few widening translucent rings (only when the edge shows).
    if (vx0 > 0 || vy0 > 0 || vx1 < w || vy1 < h)
        for (int i = 6; i >= 1; --i) {
            const double rx0 = std::max(-8.0, x0 - i), ry0 = std::max(-8.0, y0 - i + 3);
            const double rx1 = std::min(w + 8.0, x1 + i), ry1 = std::min(h + 8.0, y1 + i + 3);
            if (rx1 > rx0 && ry1 > ry0) fill(s, rect(rx0, ry0, rx1 - rx0, ry1 - ry0), 0, 0.05f);
        }

    const auto view = rect(vx0, vy0, vx1 - vx0, vy1 - vy0);
    gtk_snapshot_push_clip(s, &view);
    // Transparency: the checkerboard, its cells anchored to the sheet.
    if (!m_checker) {
        std::vector<std::uint32_t> px(20 * 20);
        for (int y = 0; y < 20; ++y)
            for (int x = 0; x < 20; ++x) px[static_cast<std::size_t>(y * 20 + x)] = (x < 10) == (y < 10) ? 0xfff5f5f5u : 0xffccccccu;
        m_checker = texture(20, 20, px);
    }
    const double ax = vx0 - std::fmod(vx0 - x0, 20), ay = vy0 - std::fmod(vy0 - y0, 20);
    const auto cell = rect(ax, ay, 20, 20);
    gtk_snapshot_push_repeat(s, &view, &cell);
    gtk_snapshot_append_scaled_texture(s, m_checker->gobj(), GSK_SCALING_FILTER_NEAREST, &cell);
    gtk_snapshot_pop(s);

    // s010 m4: which mip: 1/2^level >= zoom (level 0: the tile itself).
    int level = 0;
    while (level < kMips && std::ldexp(1.0, -(level + 1)) >= m_zoom - 1e-9) ++level;
    const double f = std::ldexp(1.0, level);   // image px per texture px
    const int mw = (m_iw + (1 << level) - 1) >> level, mh = (m_ih + (1 << level) - 1) >> level;
    // What the view needs, in the level's pixels.
    const int nx0 = std::clamp(static_cast<int>(std::floor(to_image_x(vx0) / f)), 0, mw - 1);
    const int ny0 = std::clamp(static_cast<int>(std::floor(to_image_y(vy0) / f)), 0, mh - 1);
    const int nx1 = std::clamp(static_cast<int>(std::ceil(to_image_x(vx1) / f)), nx0 + 1, mw);
    const int ny1 = std::clamp(static_cast<int>(std::ceil(to_image_y(vy1) / f)), ny0 + 1, mh);
    auto& p = m_picture;
    if (!p.texture || p.level != level || p.at != m_pixels_at || nx0 < p.x || ny0 < p.y || nx1 > p.x + p.w || ny1 > p.y + p.h) {
        p.level = level;
        p.at = m_pixels_at;
        p.x = std::max(0, nx0 - kMargin);
        p.y = std::max(0, ny0 - kMargin);
        p.w = std::min(mw, nx1 + kMargin) - p.x;
        p.h = std::min(mh, ny1 + kMargin) - p.y;
        gather(p);
    }
    // At the sheet's own edges, out to its whole pixel: no sliver of
    // checkerboard down the side.
    const double tx0 = p.x == 0 ? std::min(x0, to_screen_x(0)) : to_screen_x(p.x * f);
    const double ty0 = p.y == 0 ? std::min(y0, to_screen_y(0)) : to_screen_y(p.y * f);
    const double tx1 = p.x + p.w == mw ? std::max(x1, to_screen_x(mw * f)) : to_screen_x((p.x + p.w) * f);
    const double ty1 = p.y + p.h == mh ? std::max(y1, to_screen_y(mh * f)) : to_screen_y((p.y + p.h) * f);
    const auto where = rect(tx0, ty0, tx1 - tx0, ty1 - ty0);
    gtk_snapshot_append_scaled_texture(s, p.texture->gobj(), m_zoom < 1 ? GSK_SCALING_FILTER_LINEAR : GSK_SCALING_FILTER_NEAREST, &where);
    gtk_snapshot_pop(s);
    return true;
}

// The tiles' pixels under p's box, at p's level, into one texture. A tile that
// has the level is copied row by row; one that doesn't (a preview at another
// level, s046) is scaled into its place.
void CanvasView::gather(Picture& p) {
    m_gather.assign(static_cast<std::size_t>(p.w) * static_cast<std::size_t>(p.h), 0);
    const int side = kTile >> p.level;
    Cairo::RefPtr<Cairo::ImageSurface> whole;   // m_gather, for the scaled ones
    Cairo::RefPtr<Cairo::Context> cr;
    for (int row = p.y / side; row <= std::min(m_rows - 1, (p.y + p.h - 1) / side); ++row)
        for (int col = p.x / side; col <= std::min(m_cols - 1, (p.x + p.w - 1) / side); ++col) {
            const Held& t = m_grid[static_cast<std::size_t>(row) * static_cast<std::size_t>(m_cols) + static_cast<std::size_t>(col)];
            Cairo::RefPtr<Cairo::ImageSurface> src = t.surface;
            if (t.preview) src = t.preview;   // newer than the held tile
            else if (p.level > 0 && !t.mips.empty()) src = t.mips[static_cast<std::size_t>(std::min<int>(p.level, static_cast<int>(t.mips.size())) - 1)];
            if (!src) continue;
            const int tw = (t.w + (1 << p.level) - 1) >> p.level, th = (t.h + (1 << p.level) - 1) >> p.level;
            const int ox = col * side - p.x, oy = row * side - p.y;   // the tile's corner in the texture
            if (src->get_width() == tw && src->get_height() == th) {
                const int x0 = std::max(0, -ox), x1 = std::min(tw, p.w - ox);
                const int y0 = std::max(0, -oy), y1 = std::min(th, p.h - oy);
                if (x1 <= x0) continue;
                const unsigned char* from = src->get_data();
                const int stride = src->get_stride();
                for (int y = y0; y < y1; ++y)
                    std::memcpy(m_gather.data() + static_cast<std::size_t>(oy + y) * static_cast<std::size_t>(p.w) + static_cast<std::size_t>(ox + x0),
                                from + static_cast<std::size_t>(y) * static_cast<std::size_t>(stride) + static_cast<std::size_t>(x0) * 4,
                                static_cast<std::size_t>(x1 - x0) * 4);
                continue;
            }
            if (!cr) {
                whole = Cairo::ImageSurface::create(reinterpret_cast<unsigned char*>(m_gather.data()), Cairo::Surface::Format::ARGB32, p.w, p.h, p.w * 4);
                cr = Cairo::Context::create(whole);
                cr->set_operator(Cairo::Context::Operator::SOURCE);
            } else whole->mark_dirty();   // rows were copied in since
            cr->save();
            cr->rectangle(ox, oy, tw, th);
            cr->clip();
            cr->translate(ox, oy);
            cr->scale(static_cast<double>(tw) / src->get_width(), static_cast<double>(th) / src->get_height());
            auto pat = Cairo::SurfacePattern::create(src);
            pat->set_filter(Cairo::SurfacePattern::Filter::GOOD);
            pat->set_extend(Cairo::Pattern::Extend::PAD);
            cr->set_source(pat);
            cr->paint();
            cr->restore();
            whole->flush();
        }
    p.texture = texture(p.w, p.h, m_gather);
}

// ── the ants ────────────────────────────────────────────────────────────────
// A dark line with light dashes marching on it: the dark shows on a light
// picture, the light on a dark one. The dashes run along the whole line, not
// from each pixel edge anew, so a curve's staircase marches too.

// A bucket's segments joined end to end, made the first time it is in view.
const std::vector<std::vector<core::select::Pt>>& CanvasView::chains(std::size_t b) {
    using Pt = core::select::Pt;
    if (m_chains.empty()) m_chains.resize(m_ants->first.size() - 1);
    auto& slot = m_chains[b];
    if (slot) return *slot;
    slot.emplace();
    const auto* seg = m_ants->segs.data() + m_ants->first[b];
    const std::size_t n = m_ants->first[b + 1] - m_ants->first[b];
    struct End { std::int64_t key; std::uint32_t seg; };
    const auto key = [](int x, int y) { return (static_cast<std::int64_t>(y) << 32) | static_cast<std::uint32_t>(x); };
    std::vector<End> ends;
    ends.reserve(n * 2);
    for (std::uint32_t i = 0; i < n; ++i) {
        ends.push_back({key(seg[i].x0, seg[i].y0), i});
        ends.push_back({key(seg[i].x1, seg[i].y1), i});
    }
    std::sort(ends.begin(), ends.end(), [](const End& a, const End& c) { return a.key < c.key; });
    std::vector<char> used(n, 0);
    // Walk on from (x, y), adding the far end of each segment met.
    const auto walk = [&](int x, int y, std::vector<Pt>& out) {
        for (;;) {
            const auto k = key(x, y);
            auto it = std::lower_bound(ends.begin(), ends.end(), k, [](const End& e, std::int64_t v) { return e.key < v; });
            while (it != ends.end() && it->key == k && used[it->seg]) ++it;
            if (it == ends.end() || it->key != k) return;
            used[it->seg] = 1;
            const auto& g = seg[it->seg];
            const bool from0 = key(g.x0, g.y0) == k;
            x = from0 ? g.x1 : g.x0;
            y = from0 ? g.y1 : g.y0;
            out.push_back({static_cast<double>(x), static_cast<double>(y)});
        }
    };
    for (std::uint32_t i = 0; i < n; ++i) {
        if (used[i]) continue;
        used[i] = 1;
        std::vector<Pt> back, line;
        walk(seg[i].x0, seg[i].y0, back);
        line.assign(back.rbegin(), back.rend());
        line.push_back({static_cast<double>(seg[i].x0), static_cast<double>(seg[i].y0)});
        line.push_back({static_cast<double>(seg[i].x1), static_cast<double>(seg[i].y1)});
        walk(seg[i].x1, seg[i].y1, line);
        slot->push_back(std::move(line));
    }
    return *slot;
}

// Cut a line (screen px) into the blocks it crosses, each piece knowing how
// far along the line it starts, so the dashes carry on from block to block.
void CanvasView::lay(March& m, const std::vector<core::select::Pt>& line, int w, int h) {
    constexpr double kPad = 3;
    double along = 0;
    std::map<std::pair<int, int>, std::size_t> last;   // block -> the piece this line last added to
    for (std::size_t i = 1; i < line.size(); ++i) {
        const auto a = line[i - 1], b = line[i];
        const double dx = b.x - a.x, dy = b.y - a.y, len = std::hypot(dx, dy);
        if (len <= 0) continue;
        // The part of it in the window.
        double t0 = 0, t1 = 1;
        const auto clip = [&](double from, double d, double lo, double hi) {
            if (d == 0) return from >= lo && from <= hi;
            double u = (lo - from) / d, v = (hi - from) / d;
            if (u > v) std::swap(u, v);
            t0 = std::max(t0, u);
            t1 = std::min(t1, v);
            return t0 < t1;
        };
        if (clip(a.x, dx, -kPad, w + kPad) && clip(a.y, dy, -kPad, h + kPad)) {
            const int parts = std::max(1, static_cast<int>(std::ceil((t1 - t0) * len / 48)));
            for (int k = 0; k < parts; ++k) {
                const double u = t0 + (t1 - t0) * k / parts, v = t0 + (t1 - t0) * (k + 1) / parts;
                const core::select::Pt p{a.x + dx * u, a.y + dy * u}, q{a.x + dx * v, a.y + dy * v};
                const int c0 = static_cast<int>(std::floor((std::min(p.x, q.x) - kPad) / kBlock)), c1 = static_cast<int>(std::floor((std::max(p.x, q.x) + kPad) / kBlock));
                const int r0 = static_cast<int>(std::floor((std::min(p.y, q.y) - kPad) / kBlock)), r1 = static_cast<int>(std::floor((std::max(p.y, q.y) + kPad) / kBlock));
                for (int r = std::max(0, r0); r <= r1 && r * kBlock < h; ++r)
                    for (int c = std::max(0, c0); c <= c1 && c * kBlock < w; ++c) {
                        auto& pieces = m.blocks[{c, r}];
                        const auto it = last.find({c, r});
                        if (it != last.end()) {
                            auto& end = pieces[it->second].pts.back();
                            if (std::abs(end.x - p.x) < 1e-6 && std::abs(end.y - p.y) < 1e-6) { pieces[it->second].pts.push_back(q); continue; }
                        }
                        last[{c, r}] = pieces.size();
                        pieces.push_back({along + u * len, {p, q}});
                    }
            }
        }
        along += len;
    }
    m.any = !m.blocks.empty();
}

void CanvasView::draw_march(GtkSnapshot* s, const March& m, double phase, int w, int h) {
    for (const auto& [at, pieces] : m.blocks) {
        const double x = at.first * kBlock, y = at.second * kBlock;
        auto cr = cairo(s, rect(x, y, std::min<double>(kBlock, w - x), std::min<double>(kBlock, h - y)));
        cr->set_line_join(Cairo::Context::LineJoin::ROUND);
        const auto trace = [&](const Piece& p) {
            cr->move_to(p.pts.front().x, p.pts.front().y);
            for (std::size_t i = 1; i < p.pts.size(); ++i) cr->line_to(p.pts[i].x, p.pts[i].y);
        };
        for (const auto& p : pieces) trace(p);
        cr->set_source_rgba(0, 0, 0, 0.35);
        cr->set_line_width(4);
        cr->stroke_preserve();
        cr->set_source_rgb(0, 0, 0);
        cr->set_line_width(2.4);
        cr->stroke();
        cr->set_source_rgb(1, 1, 1);
        cr->set_line_width(1.8);
        for (const auto& p : pieces) {
            trace(p);
            cr->set_dash(std::vector<double>{kAntPeriod - 4, 4}, std::fmod(p.along - phase + kAntPeriod, kAntPeriod));
            cr->stroke();
        }
    }
}

void CanvasView::draw_ants(GtkSnapshot* s, int w, int h) {
    if (!m_ants) { m_march.any = false; return; }
    // s049: the zoom wants ants at another level -- ask once; keep these up.
    const int want = ants_level();
    if (want != m_ants->level && want != m_ants_asked) {
        m_ants_asked = want;
        Glib::signal_idle().connect_once([this] { m_ants_level_signal.emit(); });
    }
    const std::array<double, 7> view{m_zoom, m_cx, m_cy, double(w), double(h), double(m_ants_dx), double(m_ants_dy)};
    if (!m_march.valid || m_march.view != view) {
        m_march = {};
        m_march.valid = true;
        m_march.view = view;
        // s049: only the buckets the view shows (image coords, the drag undone; s016).
        const int cell = m_ants->cell;
        const int c0 = std::max(0, static_cast<int>(std::floor((to_image_x(0) - m_ants_dx - 1) / cell)));
        const int r0 = std::max(0, static_cast<int>(std::floor((to_image_y(0) - m_ants_dy - 1) / cell)));
        const int c1 = std::min(m_ants->cols - 1, static_cast<int>(std::floor((to_image_x(w) - m_ants_dx + 1) / cell)));
        const int r1 = std::min(m_ants->rows - 1, static_cast<int>(std::floor((to_image_y(h) - m_ants_dy + 1) / cell)));
        std::vector<core::select::Pt> line;
        for (int r = r0; r <= r1; ++r)
            for (int c = c0; c <= c1; ++c)
                for (const auto& chain : chains(static_cast<std::size_t>(r) * static_cast<std::size_t>(m_ants->cols) + static_cast<std::size_t>(c))) {
                    line.clear();
                    for (const auto& p : chain) line.push_back({to_screen_x(p.x + m_ants_dx), to_screen_y(p.y + m_ants_dy)});
                    lay(m_march, line, w, h);
                }
    }
    draw_march(s, m_march, m_ant_phase, w, h);
}

// The marquee / lasso while it's dragged: the same ants, not yet marching.
void CanvasView::draw_rubber(GtkSnapshot* s, int w, int h) {
    if (!m_rubber || m_drag.pts.empty()) return;
    std::vector<core::select::Pt> line;
    const auto add = [&](double x, double y) { line.push_back({x, y}); };
    const auto ring = [&](const core::select::Pt& at, double r) {   // the start: a click there closes
        const double x = to_screen_x(at.x), y = to_screen_y(at.y);
        auto cr = cairo(s, rect(x - r - 4, y - r - 4, 2 * r + 8, 2 * r + 8));
        cr->arc(x, y, r, 0, 2 * M_PI);
        cr->set_source_rgb(0, 0, 0);
        cr->set_line_width(3.5);
        cr->stroke_preserve();
        cr->set_source_rgb(1, 1, 1);
        cr->set_line_width(1.8);
        cr->stroke();
    };
    March m;
    const auto& a = m_drag.pts.front();
    if (m_drag.kind == Shape::Kind::Lasso) {
        const auto pts = m_mag_on ? m_mag.points() : m_lasso.points();   // s079: Magnetic; s038: the trace
        if (pts.empty()) return;
        for (const auto& p : pts) add(to_screen_x(p.x), to_screen_y(p.y));
        if (!m_mag_on && m_lasso.straight()) add(to_screen_x(m_lasso.tip().x), to_screen_y(m_lasso.tip().y));   // Alt's band
        lay(m, line, w, h);
        draw_march(s, m, 0, w, h);
        if (m_mag_on)
            for (const auto& q : m_mag.anchors()) {
                const double x = std::round(to_screen_x(q.x)), y = std::round(to_screen_y(q.y));
                fill(s, rect(x - 4, y - 4, 8, 8), 0);
                fill(s, rect(x - 2.5, y - 2.5, 5, 5), 1);
            }
        if (m_mag_on || m_lasso.straight()) ring(pts.front(), 5);
        return;
    }
    if (m_drag.pts.size() < 2) return;
    const auto& b = m_drag.pts.back();
    const double x0 = to_screen_x(std::min(a.x, b.x)), y0 = to_screen_y(std::min(a.y, b.y));
    const double x1 = to_screen_x(std::max(a.x, b.x)), y1 = to_screen_y(std::max(a.y, b.y));
    if (m_drag.kind == Shape::Kind::Rect) {
        add(x0, y0); add(x1, y0); add(x1, y1); add(x0, y1); add(x0, y0);
    } else if (x1 > x0 && y1 > y0) {
        const int n = std::clamp(static_cast<int>((x1 - x0 + y1 - y0) / 4), 48, 2000);
        for (int i = 0; i <= n; ++i)
            add((x0 + x1) / 2 + (x1 - x0) / 2 * std::cos(2 * M_PI * i / n), (y0 + y1) / 2 + (y1 - y0) / 2 * std::sin(2 * M_PI * i / n));
    }
    lay(m, line, w, h);
    draw_march(s, m, 0, w, h);
}

// ── the tools' own marks, while they are in use ─────────────────────────────
void CanvasView::draw_tools(const Cairo::RefPtr<Cairo::Context>& cr, int w, int h) {
    draw_text_overlay(cr);   // s046
    if (m_zoom_box && m_zoom_box_shown) {   // s030: the Zoom tool's box (while dragging)
        const double x0 = std::round(std::min(m_press_x, m_zbx)) + 0.5, y0 = std::round(std::min(m_press_y, m_zby)) + 0.5;
        const double x1 = std::round(std::max(m_press_x, m_zbx)) + 0.5, y1 = std::round(std::max(m_press_y, m_zby)) + 0.5;
        cr->save();
        cr->set_line_width(1);
        cr->rectangle(x0, y0, x1 - x0, y1 - y0);
        cr->set_source_rgb(1, 1, 1);
        cr->stroke_preserve();
        cr->set_source_rgb(0, 0, 0);
        cr->set_dash(std::vector<double>{4, 4}, 0);
        cr->stroke();
        cr->restore();
    }
    draw_crop(cr, w, h);
    draw_transform(cr);
    if (m_line) {   // s011: the Straighten line, and its angle
        const double ax = to_screen_x(m_line_a.x), ay = to_screen_y(m_line_a.y);
        const double bx = to_screen_x(m_line_b.x), by = to_screen_y(m_line_b.y);
        cr->save();
        cr->move_to(ax, ay);
        cr->line_to(bx, by);
        cr->set_line_width(3);
        cr->set_source_rgb(0, 0, 0);
        cr->stroke_preserve();
        cr->set_line_width(1);
        cr->set_source_rgb(1, 1, 1);
        cr->stroke();
        char buf[48];
        std::snprintf(buf, sizeof buf, "%.1f°", -std::atan2(m_line_b.y - m_line_a.y, m_line_b.x - m_line_a.x) * 180 / M_PI);
        if (m_line_gradient) std::snprintf(buf, sizeof buf, "%.0f px", std::hypot(m_line_b.x - m_line_a.x, m_line_b.y - m_line_a.y));
        auto layout = create_pango_layout(buf);
        int tw = 0, th = 0;
        layout->get_pixel_size(tw, th);
        cr->set_source_rgba(0, 0, 0, 0.7);
        cr->rectangle(bx + 12, by - th - 6, tw + 12, th + 4);
        cr->fill();
        cr->set_source_rgb(1, 1, 1);
        cr->move_to(bx + 18, by - th - 4);
        layout->show_in_cairo_context(cr);
        cr->restore();
    }
    // s032: the guides -- cyan lines across the view (the one dragged where it is
    // going; one coming out of a ruler).
    if ((m_show_guides && !m_guides.empty()) || m_guide_preview) {
        cr->save();
        cr->set_line_width(1);
        const auto line = [&](const core::Guide& g) {
            if (g.vertical) { const double sx = std::round(to_screen_x(g.at)) + 0.5; cr->move_to(sx, 0); cr->line_to(sx, h); }
            else { const double sy = std::round(to_screen_y(g.at)) + 0.5; cr->move_to(0, sy); cr->line_to(w, sy); }
        };
        cr->set_source_rgba(0.0, 0.78, 1.0, 0.9);
        if (m_show_guides)
            for (std::size_t i = 0; i < m_guides.size(); ++i) {
                core::Guide g = m_guides[i];
                if (static_cast<int>(i) == m_guide_drag) g.at = m_guide_at;
                line(g);
            }
        if (m_guide_preview) line(*m_guide_preview);
        cr->stroke();
        cr->restore();
    }
    // s031: the zero point being dragged -- a cross over the picture.
    if (m_cross) {
        cr->save();
        cr->set_line_width(1);
        const double cx = std::round(m_cross->x) + 0.5, cy = std::round(m_cross->y) + 0.5;
        for (int pass = 0; pass < 2; ++pass) {
            cr->set_source_rgba(pass, pass, pass, 0.85);
            if (pass) cr->set_dash(std::vector<double>{4, 4}, 0);
            cr->move_to(0, cy); cr->line_to(w, cy);
            cr->move_to(cx, 0); cr->line_to(cx, h);
            cr->stroke();
        }
        cr->restore();
    }
}

// ── what follows the pointer ────────────────────────────────────────────────
void CanvasView::draw_pointer(GtkSnapshot* s) {
    const auto around = [&](double x, double y, double r) { return cairo(s, rect(std::floor(x - r), std::floor(y - r), 2 * r + 2, 2 * r + 2)); };
    // s076: Liquify's brush ring.
    if (m_lq.on && m_px >= 0 && !m_space) {
        const double r = std::max(2.0, m_lq.radius * m_zoom);
        auto cr = around(m_px, m_py, std::min(r, m_vw + m_vh + 0.0) + 4);
        cr->arc(m_px, m_py, r, 0, 2 * M_PI);
        cr->set_line_width(3);
        cr->set_source_rgba(0, 0, 0, 0.5);
        cr->stroke_preserve();
        cr->set_line_width(1);
        cr->set_source_rgba(1, 1, 1, 0.9);
        cr->stroke();
        cr->arc(m_px, m_py, 1.5, 0, 2 * M_PI);
        cr->fill();
    }
    // s008 m4: the brush's outline at the pointer (its real size on screen).
    if (painting() && !m_lq.on && m_px >= 0 && !m_space) {
        const double r = std::max(1.0, m_brush / 2 * m_zoom);
        if (r >= 3) {
            auto cr = around(m_px, m_py, std::min(r * 1.4143, m_vw + m_vh + 0.0) + 4);   // a square tip's corner
            // s017: the tip's own shape -- an ellipse at its angle, or a square.
            const auto shape = [&](double rr) {
                cr->save();
                cr->translate(m_px, m_py);
                cr->rotate(-m_tip_angle * M_PI / 180);   // counter-clockwise on screen
                cr->scale(1, std::clamp(m_tip_round, 0.05, 1.0));
                if (m_tip == 1) cr->rectangle(-rr, -rr, 2 * rr, 2 * rr);
                else cr->arc(0, 0, rr, 0, 2 * M_PI);
                cr->restore();
            };
            cr->save();
            cr->set_line_width(1);
            shape(r);
            cr->set_source_rgba(0, 0, 0, 0.8);
            cr->stroke();
            shape(r + 1);
            cr->set_source_rgba(1, 1, 1, 0.8);
            cr->stroke();
            cr->restore();
        }
    }
    // s015: the Clone Stamp's source -- a crosshair where it takes from.
    if (sourced() && m_clone_set && !m_space && (!m_clone_fixed || m_px >= 0)) {
        double sx = to_screen_x(m_clone_pt.x), sy = to_screen_y(m_clone_pt.y);
        if (m_clone_fixed) {   // it walks with the pointer
            sx = m_px + m_clone_dx * m_zoom;
            sy = m_py + m_clone_dy * m_zoom;
        }
        auto cr = around(sx, sy, 12);
        cr->save();
        for (int pass = 0; pass < 2; ++pass) {
            cr->set_line_width(pass ? 1 : 3);
            cr->set_source_rgba(pass, pass, pass, 0.85);
            cr->move_to(sx - 9, sy); cr->line_to(sx + 9, sy);
            cr->move_to(sx, sy - 9); cr->line_to(sx, sy + 9);
            cr->stroke();
        }
        cr->restore();
    }
}

}  // namespace klimt
