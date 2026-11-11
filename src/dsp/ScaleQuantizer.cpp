#include "ScaleQuantizer.h"
#include <algorithm>

// ============================================================================
// 音阶模式数据
// ============================================================================
// 每个音阶用 12 元素的 bool 数组表示，从 C 开始的 12 个半音。
// true = 在音阶内，false = 不在音阶内。

const std::array<std::array<bool, 12>, ScaleQuantizer::NUM_SCALE_TYPES>
    ScaleQuantizer::scalePatterns = {{
    //                               C     C#    D     D#    E     F     F#    G     G#    A     A#    B
    /* Major (Ionian)         */  {{ true, false,true, false,true, true, false,true, false,true, false,true  }},
    /* Natural Minor (Aeolian)*/  {{ true, false,true, true, false,true, false,true, true, false,true, false }},
    /* Harmonic Minor         */  {{ true, false,true, true, false,true, false,true, true, false,false,true  }},
    /* Dorian                 */  {{ true, false,true, true, false,true, false,true, false,true, true, false }},
    /* Phrygian               */  {{ true, true, false,true, false,true, false,true, true, false,true, false }},
    /* Lydian                 */  {{ true, false,true, false,true, false,true, true, false,true, false,true  }},
    /* Mixolydian             */  {{ true, false,true, false,true, true, false,true, false,true, true, false }},
    /* Whole Tone             */  {{ true, false,true, false,true, false,true, false,true, false,true, false }},
    /* Major Pentatonic       */  {{ true, false,true, false,true, false,false,true, false,true, false,false }},
    /* Minor Pentatonic       */  {{ true, false,false,true, false,true, false,true, false,false,true, false }},
    /* Hirajoshi              */  {{ true, false,true, true, false,false,false,true, true, false,false,false }},
    /* Chromatic              */  {{ true, true, true, true, true, true, true, true, true, true, true, true  }}
}};

// ============================================================================
// 构造
// ============================================================================

ScaleQuantizer::ScaleQuantizer()
{
    rebuildScale();
}

// ============================================================================
// 设置方法
// ============================================================================

void ScaleQuantizer::setRoot(int rootNote)
{
    rootNote = std::clamp(rootNote, 0, 11);
    if (root != rootNote)
    {
        root = rootNote;
        rebuildScale();
    }
}

void ScaleQuantizer::setScaleType(ScaleType type)
{
    if (scaleType != type)
    {
        scaleType = type;
        rebuildScale();
    }
}

// ============================================================================
// 核心算法：频率量化
// ============================================================================

float ScaleQuantizer::quantize(float frequencyHz) const
{
    // 频率 -> MIDI note（浮点数）-> 四舍五入到最近整数
    const float midiFloat = freqToMidi(frequencyHz);
    const int midiNote = static_cast<int>(std::round(midiFloat));

    // 量化到音阶内最近的 note
    const int quantized = quantizeNote(midiNote);

    // 返回量化后的频率
    return midiToFreq(static_cast<float>(quantized));
}

int ScaleQuantizer::quantizeNote(int midiNote) const
{
    // 钳制到合理 MIDI 范围
    midiNote = std::clamp(midiNote, 0, 127);

    // 如果已经在音阶内，直接返回
    if (scaleNotes[midiNote % 12])
        return midiNote;

    // 向上和向下各搜索最多 6 个半音，找最近的合法 note
    // 如果距离相等，优先向下（听感上向下吸附更自然）
    for (int offset = 1; offset <= 6; ++offset)
    {
        const int below = midiNote - offset;
        const int above = midiNote + offset;

        // 优先检查向下
        if (below >= 0 && scaleNotes[below % 12])
            return below;

        if (above <= 127 && scaleNotes[above % 12])
            return above;
    }

    // 理论上不会到这里（Chromatic 音阶包含所有音符），但保险起见
    return midiNote;
}

// ============================================================================
// 核心算法：音阶内上行
// ============================================================================

int ScaleQuantizer::stepUp(int baseMidiNote, int steps) const
{
    // 先把 baseMidiNote 吸附到音阶内
    int current = quantizeNote(baseMidiNote);

    // 逐个半音向上搜索，每找到一个音阶内的 note，steps 减 1
    while (steps > 0 && current < 127)
    {
        current++;
        if (scaleNotes[current % 12])
            steps--;
    }

    return current;
}

// ============================================================================
// 工具方法
// ============================================================================

float ScaleQuantizer::midiToFreq(float midiNote)
{
    // freq = 440 * 2^((note - 69) / 12)
    return 440.0f * std::pow(2.0f, (midiNote - 69.0f) / 12.0f);
}

float ScaleQuantizer::freqToMidi(float frequencyHz)
{
    // note = 69 + 12 * log2(freq / 440)
    if (frequencyHz <= 0.0f)
        return 0.0f;
    return 69.0f + 12.0f * std::log2(frequencyHz / 440.0f);
}

// ============================================================================
// 内部方法
// ============================================================================

void ScaleQuantizer::rebuildScale()
{
    // 从原始模式数据中取出当前音阶类型的模式
    const int typeIndex = static_cast<int>(scaleType);
    const auto& pattern = scalePatterns[typeIndex];

    // 根据 root 旋转模式：
    // 例如 root=2 (D)，则原始 pattern 中 index 0 (C) 的值
    // 需要映射到 scaleNotes 中 index 2 (D) 的位置
    //
    // 公式：scaleNotes[(i + root) % 12] = pattern[i]
    for (int i = 0; i < 12; ++i)
    {
        scaleNotes[(i + root) % 12] = pattern[i];
    }
}
