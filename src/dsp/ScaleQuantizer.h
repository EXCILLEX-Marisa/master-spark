#pragma once

#include <array>
#include <cmath>

/**
 * ScaleQuantizer -- 音阶量化工具类
 *
 * 将任意频率或 MIDI note 吸附到指定音阶内最近的合法音符上。
 * 同时提供"在音阶内上行 N 步"的功能，用于 Chord 模式自动构建和弦。
 *
 * 独立于 Resochord，ModalSynth（产品名 Physical Resonator）与
 * SpectralTonalizer 复用同一音阶语义。
 */
class ScaleQuantizer
{
public:
    // ========================================================================
    // 预定义的音阶类型枚举
    // ========================================================================
    enum class ScaleType
    {
        Major = 0,
        NaturalMinor,
        HarmonicMinor,
        Dorian,
        Phrygian,
        Lydian,
        Mixolydian,
        WholeTone,
        MajorPentatonic,
        MinorPentatonic,
        Hirajoshi,
        Chromatic,
        NumTypes  // 枚举计数，不是实际音阶
    };

    static constexpr int NUM_SCALE_TYPES = static_cast<int>(ScaleType::NumTypes);

    // 音阶名称字符串（供 UI 下拉菜单使用）
    static constexpr const char* scaleTypeNames[] = {
        "Major", "Natural Minor", "Harmonic Minor",
        "Dorian", "Phrygian", "Lydian", "Mixolydian",
        "Whole Tone", "Major Pentatonic", "Minor Pentatonic",
        "Hirajoshi", "Chromatic"
    };

    // 根音名称字符串（供 UI 下拉菜单使用）
    static constexpr const char* noteNames[] = {
        "C", "C#", "D", "D#", "E", "F",
        "F#", "G", "G#", "A", "A#", "B"
    };

    ScaleQuantizer();

    /** 设置当前音阶的根音（0=C, 1=C#, ... 11=B） */
    void setRoot(int rootNote);

    /** 获取当前根音 */
    int getRoot() const { return root; }

    /** 设置当前音阶类型 */
    void setScaleType(ScaleType type);

    /** 获取当前音阶类型 */
    ScaleType getScaleType() const { return scaleType; }

    /**
     * 将任意频率吸附到当前音阶内最近的音符。
     * 返回吸附后的频率（Hz）。
     *
     * 算法：
     *   1. freq -> MIDI note（浮点数，如 440Hz -> 69.0）
     *   2. 四舍五入到最近的整数 MIDI note
     *   3. 如果在音阶内，返回该 note 的频率
     *   4. 否则向上和向下各搜索（最多6个半音），找最近的合法 note
     */
    float quantize(float frequencyHz) const;

    /**
     * 将任意 MIDI note number 吸附到当前音阶内最近的音符。
     * 返回吸附后的 MIDI note number。
     */
    int quantizeNote(int midiNote) const;

    /**
     * 从给定的 MIDI note 出发，在当前音阶内上行 steps 步。
     *
     * steps 对应音程关系：
     *   0 = Unison（自身）
     *   1 = 2nd（二度，上行1步）
     *   2 = 3rd（三度，上行2步）
     *   3 = 4th（四度，上行3步）
     *   4 = 5th（五度，上行4步）
     *   5 = 6th（六度，上行5步）
     *   6 = 7th（七度，上行6步）
     *
     * 会自动跨越八度边界（如 B -> C）。
     * 返回目标 MIDI note number。
     */
    int stepUp(int baseMidiNote, int steps) const;

    // ========================================================================
    // 工具方法：频率与 MIDI note 之间的转换
    // ========================================================================

    /** MIDI note -> 频率：freq = 440 * 2^((note - 69) / 12) */
    static float midiToFreq(float midiNote);

    /** 频率 -> MIDI note：note = 69 + 12 * log2(freq / 440) */
    static float freqToMidi(float frequencyHz);

private:
    int root = 0;  // 0=C
    ScaleType scaleType = ScaleType::Major;

    // 当前生效的音阶掩码（已根据 root 旋转）
    // scaleNotes[n] = true 表示 MIDI note n % 12 在当前音阶内
    std::array<bool, 12> scaleNotes;

    // 根据 root 和 scaleType 重新计算 scaleNotes
    void rebuildScale();

    // 预定义音阶的原始数据（根音=C 时的模式），12 个半音的 bool 数组
    static const std::array<std::array<bool, 12>, NUM_SCALE_TYPES> scalePatterns;
};
