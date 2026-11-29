// Offscreen renders of the Visage UI (no window, no JUCE): the production shell and component kit.
// Page samples render with deterministic fixture parameters and telemetry.
//   MasterSparkVisageSnapshot <output-dir>
// Exits non-zero if any render fails, has the wrong size, or comes back blank.
#include "visage_shell/VisageView.h"
#include "visage_shell/kit/KitBoard.h"
#include "BinaryData.h"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

int main(int argc, char** argv)
{
    namespace fs = std::filesystem;
    const fs::path out = argc > 1 ? fs::path(argv[1]) : fs::path("visage-snapshots");
    std::error_code error;
    fs::create_directories(out, error);
    const ms::ui::kit::FontSet fonts {
        { reinterpret_cast<const unsigned char*>(BinaryData::InterMedium_ttf), BinaryData::InterMedium_ttfSize },
        { reinterpret_cast<const unsigned char*>(BinaryData::InterSemiBold_ttf), BinaryData::InterSemiBold_ttfSize } };
    int failures = 0;
    const auto report = [&](bool ok, const std::string& name, int w, int h)
    {
        std::printf("%s %s %dx%d\n", ok ? "PASS" : "FAIL", name.c_str(), w, h);
        failures += ok ? 0 : 1;
    };

    // All three pages and both skins at each supported editor scale, plus 2x exports.
    ms::ui::ShellInfo info;
    info.version = "0.6.24";
    info.presets = { { "Bowed Resonance", "STRINGS", "", true }, { "Glass Halo", "HYBRID", "Glass-like shimmer", true },
                     { "Dark Metallic Gong", "BODY", "", true } };
    info.presetIndex = 1;
    ms::ui::ShellLive live;
    live.peak = { 0.5f, 0.42f };
    live.gainReductionDb = -0.8f;
    live.lastNote = 60;
    live.lastVelocity = 96;
    live.load = 0.034f;
    for (int i = 0; i < 192; ++i)
    {
        const float u = static_cast<float>(i) / 191.0f;
        live.scope.push_back(0.45f * std::sin(u * 3.14159f * 6.0f) * std::exp(-u * 1.2f) + 0.1f * std::sin(u * 3.14159f * 19.0f));
    }
    live.stringHz = { 261.63f, 329.63f, 392.0f, 493.88f, 587.33f, 698.46f };
    live.stringOn = { true, true, true, true, false, false };
    live.stringPeak = { 0.5f, 0.12f, 0.9f, 0.03f, 0.0f, 0.0f };
    info.selectedString = 2;
    info.linked = true;
    info.showRoot = true;
    using ms::ui::Page;
    for (int skin = 0; skin < 2; ++skin)
        for (const auto page : { Page::Master, Page::Resochord, Page::Modal })
            for (float scale : { 0.75f, 1.0f, 1.25f, 1.5f, 2.0f })
            {
                info.skin = skin;
                info.page = page;
                const auto name = std::string(skin ? "limestone_" : "carbon_")
                                + (page == Page::Master ? "master_" : page == Page::Modal ? "modal_" : "reso_")
                                + std::to_string(static_cast<int>(scale * 100)) + ".png";
                int width = 0, height = 0;
                const bool ok = ms::ui::VisageView::saveSnapshotPng(info, live, fonts, scale, (out / name).string(), &width, &height)
                    && width == static_cast<int>(1080 * scale + 0.5f) && height == static_cast<int>(720 * scale + 0.5f);
                report(ok, name, width, height);
            }

    info.page = Page::Master;
    for (int skin = 0; skin < 2; ++skin)
        for (const auto example : { ms::ui::SnapshotExciter::Strike, ms::ui::SnapshotExciter::Sustain })
        {
            info.skin = skin;
            const auto name = std::string(skin == 0 ? "carbon" : "limestone")
                            + (example == ms::ui::SnapshotExciter::Strike ? "_master_strike_100.png" : "_master_sustain_100.png");
            int width = 0, height = 0;
            const bool ok = ms::ui::VisageView::saveSnapshotPng(info, live, fonts, 1.0f, (out / name).string(),
                                                              &width, &height, example)
                && width == 1080 && height == 720;
            report(ok, name, width, height);
        }

    // Restored legacy projects use the same Modal tab with branch-specific controls.
    info.page = Page::Modal;
    info.skin = 0;
    for (int model : { 1, 2 })
    {
        info.modalModel = model;
        const std::string name = model == 1 ? "carbon_modal_strings_100.png" : "carbon_modal_grid_100.png";
        int width = 0, height = 0;
        const bool ok = ms::ui::VisageView::saveSnapshotPng(info, live, fonts, 1.0f, (out / name).string(), &width, &height)
            && width == 1080 && height == 720;
        report(ok, name, width, height);
    }

    // Kit board (board 03 of master-spark-ui-v3.html).
    for (int skin = 0; skin < 2; ++skin)
        for (float scale : { 1.0f, 2.0f })
        {
            const auto name = std::string("kit_") + (skin ? "limestone" : "carbon") + "_" + std::to_string(static_cast<int>(scale * 100)) + ".png";
            int width = 0, height = 0;
            const bool ok = ms::ui::kit::saveKitBoardPng(fonts, skin, scale, (out / name).string(), &width, &height)
                && width == static_cast<int>(1080 * scale + 0.5f) && height == static_cast<int>(720 * scale + 0.5f);
            report(ok, name, width, height);
        }
    std::printf("%s: %d failure(s)\n", failures == 0 ? "PASS" : "FAIL", failures);
    return failures == 0 ? 0 : 1;
}
