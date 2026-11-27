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

void drawPaths(Painter& p)
{
    const auto& t = p.theme();
    p.text("Audio input", 160, 17, 12, t.ink, Align::Centre);
    p.colour(t.ink2); p.circle(160, 30, 2.5f);
    p.polyline({ 160, 30, 160, 48, 64, 48, 64, 72 }, 1.3f, t.ink2);
    p.polyline({ 160, 48, 256, 48, 256, 72 }, 1.3f, t.ink2);
    p.colour(t.reso); p.ring(64, 103, 31, 1.4f);
    p.glyph(Glyph::Wave, 55, 103, t.reso);
    p.colour(t.modal); p.ring(256, 103, 31, 1.4f);
    p.ring(256, 103, 21, 1); p.ring(256, 103, 13, 1); p.ring(256, 103, 5, 1);
    p.text("Resochord", 64, 153, 12, t.ink, Align::Centre);
    p.text("ModalSynth", 256, 153, 12, t.ink, Align::Centre);
    p.polyline({ 64, 161, 64, 174, 256, 174, 256, 161 }, 1.3f, t.ink2);
    p.colour(t.ink2); p.segment(160, 174, 160, 190, 1.3f); p.circle(160, 190, 2.5f);
    p.text("Wet signal", 160, 211, 12, t.ink, Align::Centre);
}

void drawExcitation(Painter& p, const ShellRoot& root, float w, float h)
{
    const auto& t = p.theme();
    const float hammer = plain(root, "modal_hammer"), hardness = plain(root, "modal_hardness");
    const bool on = plain(root, "modal_exciter") > 0.5f;
    const float duration = 0.84f - hardness * 0.48f;
    const float stiffness = 4 + 60 * hardness * hardness;
    const float bottom = h - 16;
    std::vector<float> points;
    points.reserve(98);
    for (int i = 0; i <= 48; ++i)
    {
        const float u = static_cast<float>(i) / 48;
        const float compression = u < duration ? std::sin(pi * u / duration) : 0.0f;
        const float force = stiffness * std::pow(std::max(0.0f, compression), 1.3f);
        points.push_back(u * w);
        points.push_back(bottom - (bottom - 5) * std::sqrt(force / 64) * std::sqrt(hammer));
    }
    p.colour(t.line); p.fill(0, bottom, w, 1);
    p.polyline(points, 1.5f, on ? t.master : t.ink2);
    p.text("Contact force schematic", w * 0.5f, h - 2, 10, t.ink2, Align::Centre);
}

void drawSignal(Painter& p, const ShellRoot& root, float w)
{
    const auto& t = p.theme();
    const auto& samples = root.live().scope;
    p.text("Output trace", 0, 11, 10, t.ink2);
    p.colour(t.line); p.fill(0, 39, w, 1);
    if (samples.size() > 1)
    {
        std::vector<float> points;
        points.reserve(samples.size() * 2);
        for (size_t i = 0; i < samples.size(); ++i)
        {
            points.push_back(w * static_cast<float>(i) / static_cast<float>(samples.size() - 1));
            points.push_back(39 - 24 * std::clamp(samples[i], -1.0f, 1.0f));
        }
        p.polyline(points, 1.3f, t.ink);
    }
    p.text("L", 0, 83, 10, t.ink2);
    p.text("R", 0, 100, 10, t.ink2);
    drawPeakBars(p, root, 17, 76, w - 17, 7, 17);
    p.text("−48", 17, 113, 9, t.ink2); p.text("0 dBFS", w, 113, 9, t.ink2, Align::Right);
    p.text("Peak", 0, 135, 11, t.ink2);
    p.text(peakText(root), w, 135, 15, t.ink, Align::Right);
    p.text("GR", 0, 157, 11, t.ink2);
    p.colour(t.line); p.fill(28, 151, 179, 4);
    p.colour(t.coral); p.fill(28, 151, 179 * std::clamp(-root.meterGr() / 12, 0.0f, 1.0f), 4);
    char reduction[24];
    std::snprintf(reduction, sizeof(reduction), "%.1f dB", static_cast<double>(root.meterGr()));
    p.text(reduction, w, 157, 13, t.ink, Align::Right);
}

void drawBodySummary(Painter& p, const ShellRoot& root)
{
    const auto& t = p.theme();
    const float shape = plain(root, "modal_shape");
    const float hz = plain(root, "modal_freq");
    const auto* frequency = root.binding("modal_freq");
    p.text("ModalSynth", 160, 18, 15, t.modal, Align::Centre, true);
    p.text(frequency && hz > 0 ? midiNoteName(static_cast<int>(std::lround(69 + 12 * std::log2(hz / 440)))) : "—",
           160, 59, 37, t.ink, Align::Centre);
    p.text(text(root, "modal_freq"), 160, 80, 12, t.ink2, Align::Centre);
    for (int ring = 1; ring <= 5; ++ring)
    {
        const float radius = 14.8f * static_cast<float>(ring);
        std::vector<float> points;
        points.reserve(146);
        for (int i = 0; i <= 72; ++i)
        {
            const float a = static_cast<float>(i) * 2 * pi / 72;
            const float r = radius * (1 + 0.15f * std::cos(4 * a + shape * 0.33f));
            points.push_back(160 + r * std::sin(a));
            points.push_back(184 - r * std::cos(a));
        }
        p.polyline(points, 1, withAlpha(t.modal, 0.35f + static_cast<float>(ring) * 0.11f));
    }
    if (const auto* b = root.binding("modal_excite"); b && b->visible())
    {
        const float x = 112 + 96 * b->normalised();
        p.colour(t.ink); p.circle(x, 174, 5.4f);
        p.colour(t.coral); p.circle(x, 174, 4.2f);
    }
    if (const auto* b = root.binding("modal_listen"); b && b->visible())
    {
        const float x = 112 + 96 * b->normalised();
        p.polyline({ x - 4, 208, x, 200, x + 4, 208, x - 4, 208 }, 1.3f, t.reso);
    }
    p.text("Body schematic", 160, 276, 10, t.ink2, Align::Centre);
    if (root.info().modalModel == 0)
    {
        p.text(text(root, "modal_shape"), 160, 296, 12, t.ink, Align::Centre);
        p.text(text(root, "modal_modes") + " modes · " + text(root, "modal_mat"), 160, 312, 11, t.ink2, Align::Centre);
    }
    else
        p.text(root.info().modalModel == 1 ? "Legacy Strings" : "Legacy Grid", 160, 296, 12, t.ink, Align::Centre);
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
        p.text("Resochord", 160, 18, 15, t.reso, Align::Centre, true);
        p.text(root.info().showRoot ? text(root, "reso_scRoot") : text(root, "reso_scMode"),
               160, 59, root.info().showRoot ? 37 : 28, t.ink, Align::Centre);
        if (root.info().showRoot) p.text(text(root, "reso_scType"), 160, 80, 12, t.ink2, Align::Centre);
        drawFifths(p, root, 160, 186, 76, false);
        const auto active = std::count(root.live().stringOn.begin(), root.live().stringOn.end(), true);
        p.text(std::to_string(active) + " / 6 strings active", 160, 311, 12, t.ink2, Align::Centre);
        if (!root.live().resochordAwake) p.text("Idle", 319, 18, 10, t.ink2, Align::Right);
    };
    root.add<Screen>(page, DesignRect { 380, 69, 320, 321 }).content = [](Painter& p, float, float)
    {
        const auto& t = p.theme();
        p.text("Engine blend", 160, 18, 15, t.master, Align::Centre, true);
        p.colour(t.reso); p.circle(91, 307, 3);
        p.text("R", 99, 311, 11, t.reso);
        p.colour(t.modal); p.circle(228, 307, 3);
        p.text("M", 236, 311, 11, t.modal);
    };
    const auto& global = root.globalBindings();
    if (global.blend)
        root.add<Knob>(page, DesignRect { 427, 137, 226, 226 }, *global.blend, master, ControlFace::BlendRing);
    root.add<Screen>(page, DesignRect { 740, 69, 320, 321 }).content =
        [&root](Painter& p, float, float) { drawBodySummary(p, root); };

    root.add<Module>(page, DesignRect { 20, 409, 320, 250 }, "Engine paths", master, Glyph::Morph);
    root.add<Screen>(page, DesignRect { 20, 439, 320, 216 }).content = [](Painter& p, float, float) { drawPaths(p); };
    root.add<Module>(page, DesignRect { 380, 409, 320, 250 }, "MIDI Exciter", master, Glyph::Spark, "ModalSynth only");
    root.addBound<Toggle>(page, "modal_exciter", { 380, 443, 128, 27 }, master);
    root.addBound<Toggle>(page, "modal_excPitch", { 540, 443, 155, 27 }, master);
    root.add<Screen>(page, DesignRect { 380, 479, 320, 85 }).content =
        [&root](Painter& p, float w, float h) { drawExcitation(p, root, w, h); };
    root.addBound<Knob>(page, "modal_hammer", { 382, 574, 104, 83 }, master, ControlFace::Stack);
    root.addBound<Knob>(page, "modal_hardness", { 488, 574, 104, 83 }, master, ControlFace::Stack);
    root.addBound<Knob>(page, "modal_velBright", { 594, 574, 104, 83 }, master, ControlFace::Stack);

    root.add<Module>(page, DesignRect { 740, 409, 320, 250 }, "Signal / Limiter", master, Glyph::Wave);
    root.add<Screen>(page, DesignRect { 740, 440, 320, 165 }).content =
        [&root](Painter& p, float w, float) { drawSignal(p, root, w); };
    if (global.limiter) root.add<Toggle>(page, DesignRect { 740, 628, 130, 28 }, *global.limiter, master);
    if (global.bypass) root.add<Toggle>(page, DesignRect { 900, 628, 130, 28 }, *global.bypass, &Theme::coral);
}
}
