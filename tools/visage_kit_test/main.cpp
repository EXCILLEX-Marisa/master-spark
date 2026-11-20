// Headless interaction contract for the Visage kit (P2). Drives widgets with synthetic mouse events
// (no window, no GPU) and checks the gesture contract the host relies on:
// one begin/end pair per drag, reset and typed entry without stray gestures, disabled = inert.
#include "visage_shell/Shell.h"
#include "visage_shell/kit/Widgets.h"

#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>

using namespace ms::ui::kit;

namespace
{
int failures = 0;
void check(bool ok, const std::string& what)
{
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what.c_str());
    failures += ok ? 0 : 1;
}

visage::MouseEvent mouse(float x, float y, int clicks = 1, bool shift = false, bool right = false)
{
    visage::MouseEvent e;
    e.position = { x, y };
    e.button_id = right ? visage::kMouseButtonRight : visage::kMouseButtonLeft;
    e.button_state = e.button_id;
    e.repeat_click_count = clicks;
    e.modifiers = shift ? visage::kModifierShift : 0;
    e.is_down = true;
    return e;
}

// P4: drive the Resochord page through the shell's design-space hit test.
void resochordPage(KitContext& ctx)
{
    std::map<std::string, std::unique_ptr<StaticBinding>> page;
    for (int s = 1; s <= 6; ++s)
        for (const char* field : { "On", "Freq", "Fb", "Damp", "Lv" })
            page["reso_c" + std::to_string(s) + field] = std::make_unique<StaticBinding>(field, s <= 3 ? 1.0f : 0.0f);
    for (int s = 1; s <= 6; ++s) page["reso_det" + std::to_string(s)] = std::make_unique<StaticBinding>("DETUNE", 0.5f);
    page["reso_outputPosition"] = std::make_unique<StaticBinding>("PICKUP", 0.18f);
    page["reso_scMode"] = std::make_unique<StaticBinding>("PITCH MODE", 0.0f);
    page["reso_scMode"]->withChoices({ "Free", "Scale", "Chord", "MIDI", "MIDI All" }, 0);
    page["reso_combMode"] = std::make_unique<StaticBinding>("STRING MODEL", 0.0f);
    int selected = -1;
    ms::ui::ShellCallbacks callbacks;
    callbacks.onSelectString = [&selected](int s) { selected = s; };
    ms::ui::ShellBindings bindings;
    bindings.find = [&page](const std::string& id) -> Binding* { auto f = page.find(id); return f == page.end() ? nullptr : f->second.get(); };
    ms::ui::ShellRoot root(ctx, bindings, callbacks);
    const auto press = [&root](float x, float y, int clicks = 1) -> KitFrame*
    {
        auto* frame = root.hit(x, y);
        if (frame) frame->mouseDown(mouse(x - frame->designRect().x, y - frame->designRect().y, clicks));
        return frame;
    };
    const auto drag = [](KitFrame* frame, float x, float y)
    {
        frame->mouseDrag(mouse(x - frame->designRect().x, y - frame->designRect().y));
        frame->mouseUp(mouse(x - frame->designRect().x, y - frame->designRect().y));
    };
    const float rowY = 56 + 50;   // string 1 row centre (design space)
    auto& on5 = *page["reso_c5On"];
    press(26, rowY + 4 * 28);
    check(on5.normalised() == 1.0f && on5.begins == 1 && on5.ends == 1, "page: string 5 LED switches the string on with one gesture pair");
    auto& lv2 = *page["reso_c2Lv"];
    auto* bar = press(698 + 10, rowY + 28);
    check(bar != nullptr && lv2.begins == 1, "page: level bar press begins a gesture");
    drag(bar, 698 + 55, rowY + 28);
    check(lv2.ends == 1 && std::abs(lv2.normalised() - 0.5f) < 0.01f, "page: level bar drag maps x to level, one pair");
    press(400, rowY + 3 * 28);
    check(selected == 3, "page: clicking a row selects that string (navigation only)");
    press(612 + 2 * 23.3f + 5, 56 + 262 + 11);
    check(selected == 2, "page: inspector selector picks string 3");
    // Inspector feedback knob follows the selected string and keeps a gesture on one parameter.
    ms::ui::ShellInfo info;
    info.selectedString = 2;
    root.setInfo(info);
    auto& fb3 = *page["reso_c3Fb"];
    auto& fb5 = *page["reso_c5Fb"];
    auto* knob = press(12 + 636, 56 + 262 + 68);
    check(knob != nullptr && fb3.begins == 1, "page: inspector knob edits the selected string");
    info.selectedString = 4;
    root.setInfo(info);
    drag(knob, 12 + 636, 56 + 262 + 68 - 40);
    check(fb3.ends == 1 && fb3.sets >= 1 && fb5.begins == 0 && fb5.sets == 0, "page: selection change mid-drag cannot split the gesture");
    auto& pickup = *page["reso_outputPosition"];
    auto* handle = press(140 + 0.18f * 512, 56 + 30);
    check(handle != nullptr && pickup.begins == 1, "page: pickup handle grabs");
    drag(handle, 140 + 0.5f * 512, 56 + 30);
    check(pickup.ends == 1 && std::abs(pickup.normalised() - 0.5f) < 0.02f, "page: pickup handle drag moves the pickup");
    info.modalPage = true;
    root.setInfo(info);
    check(root.hit(26, rowY) == nullptr || root.hit(26, rowY)->designRect().w >= 800, "page: Resochord controls are inert while ModalSynth is shown");
}
}

int main()
{
    KitContext ctx(FontSet {});
    ctx.k = 1.0f;

    {   // Knob drag: one begin/end pair, 200 design px = full range, Shift = 10x finer.
        StaticBinding b("FEEDBACK", 0.25f, "25 %");
        Knob knob(ctx, 100, 100, KnobSpec {}, b);
        const float cx = knob.designRect().w * 0.5f, cy = Knob::kBubbleSpace + 23.0f + 4.0f;
        knob.mouseDown(mouse(cx, cy));
        knob.mouseDrag(mouse(cx, cy - 50));
        knob.mouseDrag(mouse(cx, cy - 100));
        knob.mouseUp(mouse(cx, cy - 100));
        check(b.begins == 1 && b.ends == 1 && b.sets == 2, "knob drag sends exactly one gesture pair");
        check(std::abs(b.normalised() - 0.75f) < 1e-4f, "knob 100 px drag moves half the range");
        knob.mouseDown(mouse(cx, cy, 1, true));
        knob.mouseDrag(mouse(cx, cy + 100, 1, true));
        knob.mouseUp(mouse(cx, cy + 100));
        check(std::abs(b.normalised() - 0.70f) < 1e-4f, "Shift drag is 10x finer");
        knob.mouseDown(mouse(cx, cy));
        knob.mouseDrag(mouse(cx, cy - 1000));
        knob.mouseUp(mouse(cx, cy - 1000));
        check(b.normalised() == 1.0f, "knob value clamps to the range");
        const int begins = b.begins;
        knob.mouseDown(mouse(cx, cy, 2));
        check(b.resets == 1 && b.begins == begins && !knob.isDragging(), "double-click on the knob restores default, no drag gesture");
        knob.mouseDown(mouse(cx, cy + 23.0f + 22.0f, 2));
        check(b.textEdits == 1 && b.resets == 1, "double-click on the value requests typed entry");
        check(b.lastEditRect.x >= knob.designRect().x && b.lastEditRect.y > knob.designRect().y
              && b.lastEditRect.x + b.lastEditRect.w <= knob.designRect().x + knob.designRect().w, "typed-entry rect lies inside the knob, in root coordinates");
    }
    {   // Disabled controls are inert.
        StaticBinding b("OFF", 0.5f);
        b.disabled();
        Knob knob(ctx, 50, 50, KnobSpec {}, b);
        knob.mouseDown(mouse(40, 50));
        knob.mouseDrag(mouse(40, 0));
        knob.mouseUp(mouse(40, 0));
        knob.mouseDown(mouse(40, 50, 2));
        check(b.begins == 0 && b.sets == 0 && b.resets == 0 && b.normalised() == 0.5f, "disabled knob ignores drag and reset");
    }
    {   // Segmented: click selects the item under the pointer, re-click of the active one is a no-op.
        StaticBinding b("Pitch mode", 0);
        b.withChoices({ "Free", "Scale", "Chord", "MIDI", "All" }, 0);
        Segmented seg(ctx, DesignRect { 0, 0, 300, 24 }, b, &Theme::reso);
        seg.mouseDown(mouse(150, 12));
        check(b.choiceIndex() == 2 && b.selections == 1, "segmented click selects the third item");
        seg.mouseDown(mouse(140, 12));
        check(b.selections == 1, "clicking the active segment does not write again");
    }
    {   // Toggle: one gesture pair per click, flips the value.
        StaticBinding b("Link", 1);
        Toggle toggle(ctx, DesignRect { 0, 0, 90, 20 }, b, &Theme::reso);
        toggle.mouseDown(mouse(10, 10));
        check(b.normalised() == 0.0f && b.begins == 1 && b.ends == 1, "toggle click flips with one gesture pair");
    }
    {   // FineSlider: absolute horizontal drag, one pair.
        StaticBinding b("Fine", 0);
        FineSlider slider(ctx, DesignRect { 0, 0, 112, 20 }, b, &Theme::reso);
        slider.mouseDown(mouse(6, 10));
        slider.mouseDrag(mouse(56, 10));
        slider.mouseUp(mouse(56, 10));
        check(b.begins == 1 && b.ends == 1 && std::abs(b.normalised() - 0.5f) < 1e-4f, "fine slider maps x to value with one pair");
    }
    {   // Readout: double-click asks the host for typed entry over the whole readout.
        StaticBinding b("Frequency", .5f, "392.00 Hz");
        Readout readout(ctx, DesignRect { 10, 20, 170, 40 }, b, &Theme::reso);
        readout.mouseDown(mouse(20, 20, 1));
        readout.mouseDown(mouse(20, 20, 2));
        check(b.textEdits == 1 && b.lastEditRect.x == 10 && b.lastEditRect.w == 170, "readout double-click requests typed entry");
    }
    resochordPage(ctx);
    std::printf("%s: %d failure(s)\n", failures == 0 ? "PASS" : "FAIL", failures);
    return failures == 0 ? 0 : 1;
}
