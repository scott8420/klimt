// core::transfer -- layers from one document into another (s022).
#include "core/Transfer.hpp"
#include "core/Smart.hpp"   // s082
#include "core/Canvas.hpp"   // reframed
#include "core/Text.hpp"     // s046

#include <algorithm>
#include <cstring>

namespace klimt::core::transfer {

namespace {
pixel::Px convert_px(const pixel::Px& p, const pixel::Format& from, const pixel::Format& to) {
    pixel::Px out{};
    const int fc = from.colour_channels(), tc = to.colour_channels();
    if (fc == tc) for (int k = 0; k < fc; ++k) out.c[static_cast<std::size_t>(k)] = p.c[static_cast<std::size_t>(k)];
    else if (fc == 3 && tc == 1) out.c[0] = 0.2126f * p.c[0] + 0.7152f * p.c[1] + 0.0722f * p.c[2];
    else if (fc == 1 && tc == 3) out.c[0] = out.c[1] = out.c[2] = p.c[0];
    const float a = from.alpha ? p.c[static_cast<std::size_t>(fc)] : 1.f;
    if (to.alpha) out.c[static_cast<std::size_t>(tc)] = a;
    if (to.depth != pixel::Depth::F32)
        for (int k = 0; k < to.channels(); ++k) out.c[static_cast<std::size_t>(k)] = std::clamp(out.c[static_cast<std::size_t>(k)], 0.f, 1.f);
    return out;
}
// 8 / 16-bit, same mode: an opaque alpha put on the end of each pixel, or the
// alpha taken off. Exactly what the float road gives (selftest_transfer).
template <std::size_t From, std::size_t To>
void realpha_run(const std::uint8_t* in, std::uint8_t* out) {
    constexpr std::size_t kColour = From < To ? From : To;
    for (std::size_t i = 0; i < static_cast<std::size_t>(pixel::kTile) * pixel::kTile; ++i, in += From, out += To)
        std::memcpy(out, in, kColour);   // `out` arrives as 0xff: a gained alpha is opaque
}
pixel::TileMap::TileRef realpha(const pixel::Tile& t, const pixel::Format& to) {
    const auto fb = static_cast<std::size_t>(t.format().bytes_per_pixel()), tb = static_cast<std::size_t>(to.bytes_per_pixel());
    std::vector<std::uint8_t> out(static_cast<std::size_t>(pixel::kTile) * pixel::kTile * tb, 0xff);
    const std::uint8_t* in = t.data();
    if      (fb == 3 && tb == 4) realpha_run<3, 4>(in, out.data());     // RGB 8, Lab 8
    else if (fb == 4 && tb == 3) realpha_run<4, 3>(in, out.data());
    else if (fb == 1 && tb == 2) realpha_run<1, 2>(in, out.data());     // Gray 8
    else if (fb == 2 && tb == 1) realpha_run<2, 1>(in, out.data());
    else if (fb == 4 && tb == 5) realpha_run<4, 5>(in, out.data());     // CMYK 8
    else if (fb == 5 && tb == 4) realpha_run<5, 4>(in, out.data());
    else {                                                             // the 16-bit ones
        const std::size_t n = std::min(fb, tb);
        for (std::size_t i = 0; i < static_cast<std::size_t>(pixel::kTile) * pixel::kTile; ++i)
            std::memcpy(out.data() + i * tb, in + i * fb, n);
    }
    return pixel::Tile::from_bytes(to, std::move(out));
}
pixel::TileMap::TileRef convert_tile(const pixel::TileMap::TileRef& t, const pixel::Format& to) {
    if (!t) return nullptr;
    const auto& from = t->format();
    if (t->is_uniform()) return pixel::Tile::uniform(to, convert_px(t->get(0, 0), from, to));
    // s100a: only the alpha differs (every JPEG that opens gains one): the
    // stored colour bytes copied as they are, not through float a pixel at a time.
    if (from.mode == to.mode && from.depth == to.depth && from.alpha != to.alpha && to.depth != pixel::Depth::F32)
        return realpha(*t, to);
    pixel::TileWriter w(to, pixel::transparent());
    for (int y = 0; y < pixel::kTile; ++y)
        for (int x = 0; x < pixel::kTile; ++x) w.set(x, y, convert_px(t->get(x, y), from, to));
    return w.freeze();
}
void walk_in(const Document& d, const Document::Id& id, Bundle& b) {
    b.layers.emplace_back(id, *d.get(id));
    for (const auto& c : d.panel(id)) walk_in(d, c, b);
}
}  // namespace

Bundle take(const Document& d, const std::vector<Document::Id>& ids) {
    Bundle b;
    b.image = d.image();
    for (const auto& id : d.walk()) {
        if (std::find(ids.begin(), ids.end(), id) == ids.end() || !d.get(id)) continue;
        bool inside = false;
        for (const auto& r : b.roots) if (d.within(id, r)) inside = true;
        if (inside) continue;
        b.roots.push_back(id);
        walk_in(d, id, b);
    }
    if (b.roots.size() == 1) b.name = d.get(b.roots[0])->name;
    else b.name = std::to_string(b.roots.size()) + " Layers";
    return b;
}

Bundle of_image(const Image& im, std::shared_ptr<const pixel::TileMap> pixels, const std::string& name) {
    Bundle b;
    b.image = im;
    Layer l;
    l.kind = Kind::Pixel;
    l.name = name;
    l.pixels = std::move(pixels);
    b.layers.emplace_back("drop", l);
    b.roots = {"drop"};
    b.name = name;
    return b;
}

std::string refusal(const Bundle& b, const Image& into) {
    if (b.roots.empty()) return "nothing to copy";
    if (into.width <= 0 || into.height <= 0) return "there is no image there";
    const auto fm = b.image.format.mode, tm = into.format.mode;
    const bool simple = (fm == pixel::Mode::RGB || fm == pixel::Mode::Gray) && (tm == pixel::Mode::RGB || tm == pixel::Mode::Gray);
    if (fm != tm && !simple) return "CMYK and Lab layers move only into an image of the same mode, for now";
    if (!into.format.alpha && b.image.format.alpha) return "that image has no transparency";
    return {};
}

pixel::TileMap converted(const pixel::TileMap& m, const pixel::Format& to) {
    if (m.format() == to) return m;
    std::vector<pixel::TileMap::TileRef> grid;
    grid.reserve(static_cast<std::size_t>(m.cols()) * static_cast<std::size_t>(m.rows()));
    for (int r = 0; r < m.rows(); ++r)
        for (int c = 0; c < m.cols(); ++c) grid.push_back(convert_tile(m.tile(c, r), to));
    pixel::TileMap::Outside out;
    for (const auto& [k, t] : m.outside_tiles()) out[k] = convert_tile(t, to);
    return pixel::TileMap::from_tiles(to, m.width(), m.height(), std::move(grid)).with_outside(std::move(out));
}

}  // namespace klimt::core::transfer

namespace klimt::core::layers {

std::vector<Id> paste(DocJournal& j, Document& d, const transfer::Bundle& b, const Id& above) {
    const Image& to = d.image();
    if (!transfer::refusal(b, to).empty()) return {};
    const auto& from = b.image;
    // What was dragged lands in view: its CONTENT's box (every pixel layer's
    // pixels, within its image) centred on the target -- the canvas centred
    // when there are no pixels (adjustment layers, empty ones).
    pixel::Rect box{};
    for (const auto& [id, l] : b.layers) {
        if (!l.pixels) continue;
        const auto r = canvas::content_bounds(*l.pixels).intersect({0, 0, from.width, from.height});
        if (r.empty()) continue;
        if (box.empty()) box = r;
        else {
            const int x0 = std::min(box.x, r.x), y0 = std::min(box.y, r.y);
            const int x1 = std::max(box.x + box.w, r.x + r.w), y1 = std::max(box.y + box.h, r.y + r.h);
            box = {x0, y0, x1 - x0, y1 - y0};
        }
    }
    if (box.empty()) box = {0, 0, from.width, from.height};
    const int ox = (to.width - box.w) / 2 - box.x, oy = (to.height - box.h) / 2 - box.y;
    const auto mask_to = d.mask_format();
    const auto fit = [&](const std::shared_ptr<const pixel::TileMap>& m, const pixel::Format& f) -> std::shared_ptr<const pixel::TileMap> {
        if (!m) return nullptr;
        pixel::TileMap c = transfer::converted(*m, f);
        if (ox != 0 || oy != 0 || c.width() != to.width || c.height() != to.height)
            c = canvas::reframed(c, to.width, to.height, ox, oy, pixel::transparent());
        return std::make_shared<const pixel::TileMap>(std::move(c));
    };
    std::vector<std::pair<Id, Layer>> fitted;
    for (const auto& [id, l0] : b.layers) {
        Layer l = l0;
        l.pixels = fit(l.pixels, to.format);
        l.mask = fit(l.mask, mask_to);
        l.filter_mask = fit(l.filter_mask, mask_to);
        if (l.kind == Kind::Text && l.text) {   // s046: the type moves with the rest and stays live
            l.text = std::make_shared<const text::Spec>(text::mapped(*l.text, {1, 0, 0, 1, double(ox), double(oy)}));
            l.pixels = text_pixels(to, *l.text);
        }
        if (l.kind == Kind::Smart && l.smart && l.smart->source) {   // s082: the picture goes whole, its map slid, drawn again
            smart::Smart sm = smart::with_map(*l.smart, xform::Projective(xform::Affine::translate(ox, oy)) * smart::map_of(*l.smart));
            sm.source = std::make_shared<const pixel::TileMap>(transfer::converted(*sm.source, to.format));
            auto px = smart::rendered(to, sm);
            if (!px) return {};
            l.pixels = *px;
            l.smart = std::make_shared<const smart::Smart>(std::move(sm));
        }
        if (!l.pixels && l.kind == Kind::Pixel && l0.pixels) return {};
        fitted.emplace_back(id, std::move(l));
    }
    return insert(j, d, "Paste " + (b.roots.size() == 1 ? "“" + b.name + "”" : b.name), fitted, b.roots, above);
}

}  // namespace klimt::core::layers
