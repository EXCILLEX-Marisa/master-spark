#include "Shell.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>

namespace ms::ui
{
namespace
{
using namespace kit;
constexpr float pi = std::numbers::pi_v<float>;

std::string text(const ShellRoot& root, const char* id)
{
    const auto* binding = root.binding(id);
    if (binding == nullptr) return {};
    const auto index = binding->choiceIndex();
    if (index >= 0)
    {
        const auto choices = binding->choices();
        if (static_cast<size_t>(index) < choices.size()) return choices[static_cast<size_t>(index)];
    }
    return binding->valueText();
}

float plain(const ShellRoot& root, const char* id)
{
    const auto* binding = root.binding(id);
    return binding ? binding->plainValue() : 0.0f;
}

void drawPaths(Painter& p, const ShellRoot& root)
{
    const auto& t = p.theme();
    const auto* source = root.binding("modal_exciter");
    const auto* target = root.binding("exciter_target");
    const int input = source ? source->choiceIndex() : 0, destination = target ? target->choiceIndex() : 0;
    const bool bypassed = root.live().bypassed;
    const auto sourceGlyph = input == 1 ? Glyph::SourceMidi : input == 2 ? Glyph::SourceMix : Glyph::SourceAudio;
    p.glyph(sourceGlyph, 105, 12, t.master);
    p.text(input == 1 ? "MIDI exciter" : input == 2 ? "Audio + MIDI" : "Audio input", 165, 16, 11, t.ink, Align::Centre);
    p.colour(t.ink2); p.circle(160, 27, 2.3f);
    p.polyline({ 160, 29, 160, 47 }, 1.05f, t.ink2);
    const auto engine = [&](float x, int targetIndex, Glyph glyph, const char* name, std::uint32_t accent)
    {
        const bool midi = input != 0 && (destination == targetIndex || destination == 2);
        const bool routed = !bypassed && (input != 1 || midi);
        const auto colour = routed ? accent : t.ink3;
        p.polyline({ 160, 47, x, 47, x, 73 }, 1.1f, routed ? (midi ? accent : t.ink2) : t.line);
        p.colour(t.surface); p.circle(x, 100, 27);
        p.colour(colour); p.ring(x, 100, 27, 1.15f);
        p.glyph(glyph, x - 10, 100, colour, 20);
        p.text(name, x, 143, 12, routed ? t.ink : t.ink3, Align::Centre);
        p.colour(routed ? t.ink2 : t.line); p.segment(x, 151, x, 175, 1.05f, false);
    };
    engine(69, 1, Glyph::Strings, "Resochord", t.reso);
    engine(251, 0, Glyph::Modes, "ModalSynth", t.modal);
    p.polyline({ 69, 175, 251, 175 }, 1.05f, t.ink2);
    p.colour(t.ink2); p.segment(160, 175, 160, 193, 1.05f); p.circle(160, 194, 2.3f);
    p.text(bypassed ? "Wet signal bypassed" : "Wet signal", 160, 211, 11,
           bypassed ? t.warning : t.ink2, Align::Centre);
}

void drawExcitation(Painter& p, const ShellRoot& root, float w, float h)
{
    const auto& t = p.theme();
    const auto* source = root.binding("modal_exciter");
    const auto* articulation = root.binding("exciter_articulation");
    const int mode = source ? source->choiceIndex() : 0;
    std::string info = "External audio drives the wet path";
    if (mode > 0)
        info = articulation && articulation->choiceIndex() == 1
            ? "Hold to sustain · Release to let ring" : "One strike per note-on";
    p.text(info, w * 0.5f, h - 6, 11, mode > 0 ? t.master : t.ink2, Align::Centre);
}

void drawSignal(Painter& p, const ShellRoot& root, float w)
{
    const auto& t = p.theme();
    const auto& samples = root.live().scope;
    p.text("Output trace", 0, 11, 10, t.ink2);
    p.colour(t.surface); p.fill(0, 20, w, 49);
    p.colour(t.track); p.fill(7, 44, w - 14, 1);
    if (samples.size() > 1)
    {
        std::vector<float> points;
        points.reserve(samples.size() * 2);
        for (size_t i = 0; i < samples.size(); ++i)
        {
            points.push_back(7 + (w - 14) * static_cast<float>(i) / static_cast<float>(samples.size() - 1));
            points.push_back(44 - 22 * std::clamp(samples[i], -1.0f, 1.0f));
        }
        p.polyline(points, 1.3f, t.ink);
    }
    p.text("L", 0, 98, 10, t.ink2);
    p.text("R", 0, 111, 10, t.ink2);
    drawPeakBars(p, root, 17, 91, w - 17, 6, 13, 40);
    p.text("−48", 17, 123, 9, t.ink2); p.text("0 dBFS", w, 123, 9, t.ink2, Align::Right);
    p.text("Peak", 0, 150, 11, t.ink2);
    drawPeakValue(p, root, w, 150, 15, t.ink, Align::Right);
    p.text("GR", 0, 177, 11, t.ink2);
    p.colour(t.line); p.fill(31, 171, 212, 4);
    p.colour(t.coral); p.fill(31, 171, 212 * std::clamp(-root.meterGr() / 12, 0.0f, 1.0f), 4);
    char reduction[24];
    std::snprintf(reduction, sizeof(reduction), "%.1f dB", static_cast<double>(root.meterGr()));
    p.number(reduction, w, 177, 13, t.ink, Align::Right);
}

void drawBodySummary(Painter& p, const ShellRoot& root)
{
    const auto& t = p.theme();
    const float shape = plain(root, "modal_shape");
    const float hz = plain(root, "modal_freq");
    const auto* frequency = root.binding("modal_freq");
    p.text("ModalSynth", 160, 14, 14, t.modal, Align::Centre, true);
    p.text(frequency && hz > 0 ? midiNoteName(static_cast<int>(std::lround(69 + 12 * std::log2(hz / 440)))) : "—",
           160, 53, 37, t.ink, Align::Centre);
    p.text(text(root, "modal_freq"), 160, 72, 12, t.ink2, Align::Centre);
    for (int ring = 1; ring <= 7; ++ring)
    {
        const float radius = 10.25f * static_cast<float>(ring);
        std::vector<float> points;
        points.reserve(146);
        for (int i = 0; i <= 72; ++i)
        {
            const float a = static_cast<float>(i) * 2 * pi / 72;
            const float r = radius * (1 + 0.15f * std::cos(4 * a + shape * 0.33f));
            points.push_back(160 + r * std::sin(a));
            points.push_back(172 - r * std::cos(a));
        }
        p.polyline(points, 1, withAlpha(t.modal, 0.38f + static_cast<float>(ring) * 0.085f));
    }
    if (const auto* b = root.binding("modal_excite"); b && b->visible())
    {
        const float x = 112 + 96 * b->normalised();
        p.colour(t.ink); p.circle(x, 158, 5.4f);
        p.colour(t.coral); p.circle(x, 158, 4.2f);
    }
    if (const auto* b = root.binding("modal_listen"); b && b->visible())
    {
        const float x = 112 + 96 * b->normalised();
        p.polyline({ x - 5, 197, x, 188, x + 5, 197, x - 5, 197 }, 1.3f, t.reso);
    }
    p.text("Body schematic", 160, 267, 10, t.ink2, Align::Centre);
    if (root.info().modalModel == 0)
    {
        p.text(text(root, "modal_shape"), 160, 283, 12, t.ink, Align::Centre);
        p.text(text(root, "modal_modes") + " modes · " + text(root, "modal_mat"), 160, 298, 11, t.ink2, Align::Centre);
    }
    else
        p.text(root.info().modalModel == 1 ? "Legacy Strings" : "Legacy Grid", 160, 283, 12, t.ink, Align::Centre);
    if (!root.live().modalAwake) p.text("Idle", 319, 18, 10, t.ink2, Align::Right);
}
}

void addMasterPage(ShellRoot& root)
{
    constexpr auto page = Page::Master;
    constexpr auto master = &Theme::master;
    root.add<Screen>(page, DesignRect { 20, 69, 320, 321 }).content = [&root](Painter& p, float, float)
    {
        const auto& t = p.theme();
        p.text("Resochord", 160, 14, 14, t.reso, Align::Centre, true);
        p.text(root.info().showRoot ? text(root, "reso_scRoot") : text(root, "reso_scMode"),
               160, 53, root.info().showRoot ? 37 : 28, t.ink, Align::Centre);
        if (root.info().showRoot) p.text(text(root, "reso_scType"), 160, 72, 12, t.ink2, Align::Centre);
        drawFifths(p, root, 160, 175, 80, false);
        const auto active = std::count(root.live().stringOn.begin(), root.live().stringOn.end(), true);
        p.text(std::to_string(active) + " / 6 strings active", 160, 298, 12, t.ink2, Align::Centre);
        if (!root.live().resochordAwake) p.text("Idle", 319, 18, 10, t.ink2, Align::Right);
    };
    root.add<Screen>(page, DesignRect { 380, 69, 320, 321 }).content = [](Painter& p, float, float)
    {
        const auto& t = p.theme();
        p.text("Engine blend", 160, 14, 14, t.master, Align::Centre, true);
        p.colour(t.reso); p.circle(105, 294, 3);
        p.text("R", 114, 298, 11, t.reso);
        p.colour(t.modal); p.circle(207, 294, 3);
        p.text("M", 216, 298, 11, t.modal);
    };
    const auto& global = root.globalBindings();
    if (global.blend)
        root.add<Knob>(page, DesignRect { 427, 123, 226, 226 }, *global.blend, master, ControlFace::BlendRing);
    root.add<Screen>(page, DesignRect { 740, 69, 320, 321 }).content =
        [&root](Painter& p, float, float) { drawBodySummary(p, root); };

    root.add<Module>(page, DesignRect { 20, 400, 320, 260 }, "Engine paths", master, Glyph::Target);
    root.add<Screen>(page, DesignRect { 20, 437, 320, 216 }).content = [&root](Painter& p, float, float) { drawPaths(p, root); };
    root.add<Module>(page, DesignRect { 380, 400, 320, 260 }, "Exciter", master, Glyph::Excite);
    root.add<Screen>(page, DesignRect { 381, 423, 318, 16 }).content =
        [](Painter& p, float, float) { p.text("Source", 0, 11, 10, p.theme().ink2); };
    root.addBound<Segmented>(page, "modal_exciter", { 381, 441, 318, 30 }, master);
    root.addBound<Dropdown>(page, "exciter_target", { 381, 492, 148, 20 }, master);
    root.addBound<Dropdown>(page, "exciter_articulation", { 550, 492, 149, 20 }, master);
    root.addBound<Toggle>(page, "modal_excPitch", { 381, 518, 148, 26 }, master);
    root.addBound<Knob>(page, "modal_hammer", { 389, 557, 152, 70 }, master);
    root.addBound<Knob>(page, "modal_hardness", { 539, 557, 152, 70 }, master);
    root.add<Screen>(page, DesignRect { 380, 640, 320, 22 }).content =
        [&root](Painter& p, float w, float h) { drawExcitation(p, root, w, h); };

    root.add<Module>(page, DesignRect { 740, 400, 320, 260 }, "Signal / Limiter", master, Glyph::Signal);
    root.add<Screen>(page, DesignRect { 741, 433, 318, 191 }).content =
        [&root](Painter& p, float w, float) { drawSignal(p, root, w); };
    if (global.limiter) root.add<Toggle>(page, DesignRect { 741, 632, 130, 28 }, *global.limiter, master);
    if (global.bypass) root.add<Toggle>(page, DesignRect { 915, 632, 130, 28 }, *global.bypass, &Theme::coral);
}
}
