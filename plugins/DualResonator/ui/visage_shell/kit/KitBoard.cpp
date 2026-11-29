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
    const auto reso = &Theme::reso, modal = &Theme::modal, master = &Theme::master;
    add<Module>(DesignRect { 30, 79, 1020, 200 }, "Parameter controls", reso, Glyph::Tone);
    add<Knob>(DesignRect { 30, 120, 153, 70 }, binding("Damping", 0.756f, "8.00 kHz"), reso);
    auto& zero = binding("Output", 0.54f, "-4.6 dB").withRange(-24, 12);
    add<Knob>(DesignRect { 200, 120, 150, 70 }, zero, master);
    add<Knob>(DesignRect { 369, 120, 193, 48 }, binding("Shape", 0.16f, "Beam → Membrane"), modal, ControlFace::Morph, 8);
    add<Knob>(DesignRect { 583, 120, 162, 48 }, binding("Listen", 0.41f, "0.41"), modal, ControlFace::Position);
    add<Knob>(DesignRect { 769, 120, 143, 48 }, binding("Modes", 0.71f, "24"), modal, ControlFace::Steps, 29);
    add<Toggle>(DesignRect { 940, 127, 85, 28 }, binding("Freeze", 1), modal);

    auto& pitch = binding("Pitch mode", 0).withChoices({ "Free", "Scale", "Chord", "MIDI", "MIDI All" }, 2);
    add<Segmented>(DesignRect { 30, 205, 450, 28 }, pitch, reso);
    add<Dropdown>(DesignRect { 505, 207, 150, 28 }, binding("Chord", 0).withChoices({ "Major", "Lydian 13th" }, 1), reso);
    add<Knob>(DesignRect { 695, 201, 210, 38 }, binding("Blend", 0.62f), master, ControlFace::BlendTrack);

    add<Module>(DesignRect { 30, 310, 1040, 220 }, "Interaction states", master, Glyph::Position);
    auto& hover = add<Knob>(DesignRect { 30, 357, 153, 70 }, binding("Hover", 0.62f, "62 %"), reso);
    hover.setPreviewState(true, false, false);
    auto& drag = add<Knob>(DesignRect { 200, 357, 153, 70 }, binding("Active", 0.77f, "77 %"), reso);
    drag.setPreviewState(false, true, false);
    add<Knob>(DesignRect { 369, 357, 153, 70 }, binding("Invalid", 0.62f, "62 %").withInputError(), reso);
    add<Knob>(DesignRect { 538, 357, 153, 70 }, binding("Disabled", 0.62f, "62 %").disabled(), reso);
    auto& focus = add<Knob>(DesignRect { 30, 459, 153, 70 }, binding("Focus / zero", 2.0f / 3.0f, "0.0 dB").withRange(-24, 12), master);
    focus.setPreviewState(false, false, true);
    add<Knob>(DesignRect { 200, 459, 153, 70 }, binding("Positive", 0.91f, "+8.8 dB").withRange(-24, 12), master);
    add<Knob>(DesignRect { 369, 459, 153, 70 }, binding("Minimum", 0.0f, "0.00"), modal);
    add<Knob>(DesignRect { 538, 459, 153, 70 }, binding("Maximum", 1.0f, "1.00"), modal);
    add<Knob>(DesignRect { 767, 349, 257, 257 }, binding("Blend", 0.62f), master, ControlFace::BlendRing);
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
    p.text("MASTER SPARK", 30, 43, 20, p.theme().ink, Align::Left, true);
    p.text(ctx_.skin == 1 ? "Limestone" : "Carbon", 1050, 42, 13, p.theme().ink2, Align::Right);
    p.colour(p.theme().line); p.fill(30, 61, 1020, 1); p.fill(30, 285, 1020, 1);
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
