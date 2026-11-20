#pragma once
// Font bytes handed to the kit (no Visage types, so JUCE code can build these).
namespace ms::ui::kit
{
struct FontBytes { const unsigned char* data = nullptr; int size = 0; };
struct FontSet { FontBytes medium, semibold; };
}
