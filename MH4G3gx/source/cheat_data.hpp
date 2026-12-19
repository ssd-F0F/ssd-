// 自動生成: tools/convert.py
#pragma once
#include <cstdint>
#include <cstddef>

struct CheatNode
{
    const char *name;
    const char *note;
    uint16_t depth;   // 0 = 最上位
    uint8_t isFolder;
    uint32_t start;   // kCheatWords 内の開始位置
    uint32_t count;   // 32bit語数
};

extern const uint32_t kCheatWords[];
extern const CheatNode kCheatNodes[];
extern const size_t kCheatNodeCount;
