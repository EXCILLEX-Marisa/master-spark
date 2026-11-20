#include "KitBoard.h"

#include <visage/app.h>

#include <cmath>

namespace ms::ui::kit
{
namespace
{
constexpr float kPi = 3.14159265f;
}

StaticBinding& KitBoard::binding(std::string label, float value, std::string text)
{
    bindings_.push_back(std::make_unique<StaticBinding>(std::move(label), value, std::move(text)));
    return *bindings_.back();
}

KitBoard::KitBoard(KitContext& ctx) : ctx_(ctx)
{
    // KNOBS
    add<Module>(DesignRect { 16, 16, 520, 230 }, "KNOBS · 84 / 70 / 46 / 40 / 28", "K", &Theme::reso, Glyph::Dot)
        .content = [](Painter& p, float, float)
    {
        p.text("value arc + handle dot · flat cap · coloured centre dot = group colour (coral excite, yellow depth, amber space/master)",
               14, 202, 8.5f, p.theme().ink2);
    };
    struct K { float cx, cy, d; float v; const char* label; const char* text; Token dot; bool bipolar, big, off; };
    const K knobs[] {
        { 80, 110, 70, .62f, "MACRO", "62 %", &Theme::reso, false, true, false },
        { 180, 116, 46, .35f, "PRIMARY", "35 %", &Theme::reso, false, false, false },
        { 260, 118, 40, .80f, "SECOND", "80 %", &Theme::coral, false, false, false },
        { 330, 118, 40, .60f, "BIPOLAR", "+20 %", &Theme::yellow, true, false, false },
        { 400, 122, 28, .50f, "TRIM", "", &Theme::master, false, false, false },
        { 470, 118, 40, .50f, "OFF", "—", nullptr, false, false, true },
    };
    for (const auto& k : knobs)
    {
        auto& b = binding(k.label, k.v, k.text);
        if (k.off) b.disabled();
        KnobSpec spec;
        spec.diameter = k.d;
        spec.dot = k.dot;
        spec.bipolar = k.bipolar;
        spec.bigLabel = k.big;
        knobs_.push_back(&add<Knob>(k.cx, k.cy, spec, b));
    }

    // SELECTORS · TOGGLES · READOUT
    add<Module>(DesignRect { 544, 16, 520, 230 }, "SELECTORS · TOGGLES · READOUT", "S", &Theme::modal, Glyph::Key)
        .content = [](Painter& p, float, float) { p.text("fine slider", 16, 186, 8.5f, p.theme().ink2); };
    add<Segmented>(DesignRect { 560, 54, 300, 24 }, binding("Pitch mode", 0).withChoices({ "Free", "Scale", "Chord", "MIDI", "All" }, 2), &Theme::modal);
    add<Dropdown>(DesignRect { 560, 108, 180, 28 }, binding("Chord", 0).withChoices({ "Major Triad", "Lydian 13th", "Fifths" }, 1), &Theme::modal);
    add<Toggle>(DesignRect { 880, 54, 90, 20 }, binding("Link", 1), &Theme::modal);
    add<Toggle>(DesignRect { 880, 84, 90, 20 }, binding("Loop", 0), &Theme::modal);
    add<Readout>(DesignRect { 760, 108, 180, 40 }, binding("Frequency", .47f, "392.00 Hz").withSecondary("G4"), &Theme::modal);
    add<FineSlider>(DesignRect { 554, 172, 192, 20 }, binding("Fine", .5f), &Theme::modal);

    // SCREENS
    add<Module>(DesignRect { 16, 256, 520, 220 }, "SCREENS", "D", &Theme::master, Glyph::Wave);
    add<Screen>(DesignRect { 30, 290, 240, 170 }).content = [](Painter& p, float w, float h)
    {
        std::vector<float> pts;
        for (int t = 0; t <= 100; ++t)
        {
            const float u = static_cast<float>(t) / 100.0f;
            pts.push_back(10 + u * (w - 20));
            pts.push_back(h * 0.5f - 30.0f * std::sin(kPi * u) * std::sin(kPi * 4.0f * u));
        }
        p.polyline(pts, 1.6f, p.theme().reso, true);
        p.text("glow line · 24 px grid · dot texture", 10, 16, 8.5f, p.theme().screenDim);
    };
    add<Screen>(DesignRect { 282, 290, 240, 170 }).content = [](Painter& p, float, float h)
    {
        const float a[] { .9f, .5f, .75f, .3f, .6f, .2f, .45f, .15f };
        for (int i = 0; i < 8; ++i)
        {
            const float x = 18.0f + static_cast<float>(i) * 26.0f, bh = a[i] * 120.0f;
            const auto c = i % 2 ? p.theme().modal : p.theme().reso;
            p.colour(withAlpha(c, 0.35f));
            p.rounded(x, h - 20 - bh, 8, bh, 2);
            p.colour(c);
            p.rounded(x, h - 20 - bh, 8, 4, 2);
        }
        p.text("gradient bars · on-screen handles", 10, 16, 8.5f, p.theme().screenDim);
        p.colour(p.theme().master);
        p.canvas().triangleDown(164.0f * p.k(), 10.0f * p.k(), 12.0f * p.k());
        for (float y = 18; y < h - 14; y += 7) p.segment(170, y, 170, y + 3, 1.0f, false);
    };

    // PALETTE · TEXTURES
    add<Module>(DesignRect { 544, 256, 520, 220 }, "MI PALETTE · TEXTURES", "P", &Theme::coral, Glyph::Bars)
        .content = [](Painter& p, float, float)
    {
        const auto& t = p.theme();
        const std::pair<const char*, std::uint32_t> swatches[] {
            { "bg", t.bg }, { "surface", t.surface }, { "surface2", t.surface2 }, { "line", t.line }, { "ink", t.ink }, { "screen", t.screen },
            { "reso", t.reso }, { "modal", t.modal }, { "master", t.master }, { "coral", t.coral }, { "yellow", t.yellow }, { "cap", t.cap } };
        for (int i = 0; i < 12; ++i)
        {
            const float x = 16.0f + static_cast<float>(i % 6) * 82.0f, y = 36.0f + static_cast<float>(i / 6) * 42.0f;
            p.colour(swatches[i].second);
            p.rounded(x, y, 22, 22, 4);
            p.colour(t.line);
            p.border(x, y, 22, 22, 4, 1.0f);
            p.text(swatches[i].first, x + 28, y + 15, 9.0f, t.ink2);
        }
        // texture tiles
        p.colour(t.surface); p.rounded(16, 128, 110, 70, 4); p.dotGrid(17, 129, 108, 68); p.colour(t.line); p.border(16, 128, 110, 70, 4, 1.0f);
        p.colour(t.surface2); p.rounded(140, 128, 110, 70, 4); p.hatch(141, 129, 108, 68); p.colour(t.line); p.border(140, 128, 110, 70, 4, 1.0f);
        p.colour(t.surface); p.rounded(264, 128, 110, 70, 4); p.colour(t.line); p.border(264, 128, 110, 70, 4, 1.0f);
        p.registration(280, 144); p.registration(358, 182);
        p.glyph(Glyph::Wave, 282, 168, t.ink); p.glyph(Glyph::Bars, 306, 168, t.ink); p.glyph(Glyph::Morph, 328, 168, t.ink); p.glyph(Glyph::Spark, 348, 168, t.ink);
        p.text("dot grid 8 px", 71, 212, 8.5f, t.ink2, Align::Centre);
        p.text("hatch 45° · 5 px", 195, 212, 8.5f, t.ink2, Align::Centre);
        p.text("reg marks · glyphs", 319, 212, 8.5f, t.ink2, Align::Centre);
    };

    // INTERACTION states: idle, hover, drag, type, invalid, disabled
    add<Module>(DesignRect { 16, 486, 1048, 218 }, "INTERACTION", "I", &Theme::reso, Glyph::Dot).content = [](Painter& p, float, float)
    {
        const char* names[] { "idle", "hover", "drag · shift fine", "double-click · type", "invalid", "disabled" };
        for (int i = 0; i < 6; ++i) p.text(names[i], 84.0f + static_cast<float>(i) * 172.0f, 198, 9.5f, p.theme().ink, Align::Centre, true);
        // "type": the native Win32 EDIT the host places over the value (illustrated).
        const float x = 84.0f + 3 * 172.0f;
        p.colour(p.theme().screen);
        p.rounded(x - 34, 140, 68, 20, 3);
        p.colour(p.theme().reso);
        p.border(x - 34, 140, 68, 20, 3, 1.0f);
        p.text("0.62|", x, 154, 10.0f, p.theme().screenText, Align::Centre);
    };
    for (int i = 0; i < 6; ++i)
    {
        auto& b = binding("FEEDBACK", .62f, i == 3 ? "" : "62 %");
        if (i == 4) b.withInputError();
        if (i == 5) b.disabled();
        KnobSpec spec;
        spec.diameter = 46;
        spec.dot = &Theme::reso;
        auto& k = add<Knob>(100.0f + static_cast<float>(i) * 172.0f, 590.0f, spec, b);
        if (i == 1) k.setForcedState(true, false);
        if (i == 2) { k.setForcedState(false, true); }
        knobs_.push_back(&k);
    }
}

void KitBoard::resized()
{
    ctx_.k = width() / 1080.0f;
    for (auto& frame : frames_) frame->layout();
}

void KitBoard::draw(visage::Canvas& canvas)
{
    Painter p(canvas, ctx_);
    p.colour(p.theme().bg);
    p.fill(0, 0, 1080, 720);
    p.dotGrid(0, 0, 1080, 720);
}

bool saveKitBoardPng(FontSet fonts, int skin, float scale, const std::string& path, int* width, int* height)
{
    KitContext ctx(fonts);
    ctx.skin = skin;
    visage::ApplicationEditor editor;
    KitBoard board(ctx);
    editor.addChild(&board);
    editor.onResize() += [&] { board.setBounds(editor.localBounds()); };
    editor.setWindowless(static_cast<int>(std::lround(1080.0f * scale)), static_cast<int>(std::lround(720.0f * scale)));
    const auto& shot = editor.takeScreenshot();
    if (width) *width = shot.width();
    if (height) *height = shot.height();
    const bool ok = shot.width() > 0 && shot.height() > 0;
    if (ok) shot.save(path);
    editor.removeChild(&board);
    return ok;
}
}
