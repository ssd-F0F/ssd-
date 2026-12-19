#include "gateway.hpp"

namespace Gw
{
    static const int kMaxDepth = 32;
    static const uint64_t kMaxSteps = 200000;

    static size_t InstrLen(uint32_t a, uint32_t b)
    {
        if ((a >> 28) == 0xE)
            return 2 + 2 * (((size_t)b + 7) / 8);
        return 2;
    }

    static bool IsBlockOpen(uint32_t a)
    {
        uint32_t op = a >> 28;
        if (op >= 3 && op <= 0xA) return true;       // 条件分岐
        if (op == 0xC) return true;                  // ループ
        if (op == 0xD && ((a >> 24) & 0xF) == 0xD) return true; // キー条件
        return false;
    }

    // 条件が偽のとき、対応する D0/D1 の次へ。D2 に当たればその位置(D2は実行される)
    static size_t SkipBlock(const uint32_t *w, size_t n, size_t pc)
    {
        int depth = 1;
        while (pc + 1 < n)
        {
            uint32_t a = w[pc], b = w[pc + 1];
            if (IsBlockOpen(a)) depth++;
            else if ((a >> 28) == 0xD)
            {
                uint32_t sub = (a >> 24) & 0xF;
                if (sub == 0x2) return pc;
                if (sub == 0x0 || sub == 0x1)
                {
                    if (--depth == 0) return pc + 2;
                }
            }
            pc += InstrLen(a, b);
        }
        return n;
    }

    static size_t SkipToD2(const uint32_t *w, size_t n, size_t pc)
    {
        while (pc + 1 < n)
        {
            uint32_t a = w[pc], b = w[pc + 1];
            if ((a >> 28) == 0xD && ((a >> 24) & 0xF) == 0x2) return pc;
            pc += InstrLen(a, b);
        }
        return n;
    }

    static bool Cmp(uint32_t kind, uint32_t v, uint32_t y)
    {
        switch (kind)
        {
            case 0: return v < y;
            case 1: return v > y;
            case 2: return v == y;
            default: return v != y;
        }
    }

    void Run(Backend &m, const uint32_t *w, size_t n)
    {
        struct Frame { bool loop; size_t start; uint32_t left; };
        Frame st[kMaxDepth];
        int sp = 0;
        uint32_t offset = 0, data = 0;
        size_t pc = 0;
        uint64_t steps = 0;

        while (pc + 1 < n)
        {
            if (++steps > kMaxSteps) return;
            uint32_t a = w[pc], b = w[pc + 1];
            uint32_t op = a >> 28;
            uint32_t x = a & 0x0FFFFFFF;
            size_t next = pc + InstrLen(a, b);
            bool isCond = false, cond = false;

            switch (op)
            {
                case 0x0: m.Write32(x + offset, b); break;
                case 0x1: m.Write16(x + offset, (uint16_t)b); break;
                case 0x2: m.Write8(x + offset, (uint8_t)b); break;
                case 0x3: case 0x4: case 0x5: case 0x6:
                {
                    uint32_t v;
                    isCond = true;
                    cond = m.Read32(x + offset, v) && Cmp(op - 3, v, b);
                    break;
                }
                case 0x7: case 0x8: case 0x9: case 0xA:
                {
                    uint16_t v;
                    uint32_t z = b >> 16, y = b & 0xFFFF;
                    isCond = true;
                    cond = m.Read16(x + offset, v) && Cmp(op - 7, (uint32_t)v & ~z & 0xFFFF, y);
                    break;
                }
                case 0xB:
                {
                    uint32_t v;
                    if (m.Read32(x + offset, v)) offset = v;
                    else next = SkipToD2(w, n, next);   // ポインタ読み取り失敗: D2まで飛ばす(安全側)
                    break;
                }
                case 0xC:
                    if (sp < kMaxDepth) { st[sp].loop = true; st[sp].start = next; st[sp].left = b + kLoopExtra - 1; sp++; }
                    else return;
                    break;
                case 0xD:
                {
                    uint32_t sub = (a >> 24) & 0xF;
                    switch (sub)
                    {
                        case 0x0: if (sp > 0) sp--; break;
                        case 0x1:
                            if (sp > 0)
                            {
                                Frame &f = st[sp - 1];
                                if (f.loop && f.left > 0) { f.left--; next = f.start; }
                                else sp--;
                            }
                            break;
                        case 0x2:
                        {
                            bool jumped = false;
                            while (sp > 0)
                            {
                                Frame &f = st[sp - 1];
                                if (f.loop && f.left > 0) { f.left--; next = f.start; jumped = true; break; }
                                sp--;
                            }
                            if (!jumped) { offset = 0; data = 0; }
                            break;
                        }
                        case 0x3: offset = b; break;
                        case 0x4: data += b; break;
                        case 0x5: data = b; break;
                        case 0x6: m.Write32(b + offset, data); offset += 4; break;
                        case 0x7: m.Write16(b + offset, (uint16_t)data); offset += 2; break;
                        case 0x8: m.Write8(b + offset, (uint8_t)data); offset += 1; break;
                        case 0x9: { uint32_t v; if (m.Read32(b + offset, v)) data = v; break; }
                        case 0xA: { uint16_t v; if (m.Read16(b + offset, v)) data = v; break; }
                        case 0xB: { uint8_t v; if (m.Read8(b + offset, v)) data = v; break; }
                        case 0xC: offset += b; break;
                        case 0xD: isCond = true; cond = m.KeysHeld(b); break;
                        default: return;   // 未対応コード
                    }
                    break;
                }
                case 0xE:
                {
                    size_t lines = ((size_t)b + 7) / 8;
                    if (pc + 2 + lines * 2 > n) return;
                    // 小さいパッチ用バッファ(最大 0x1000 バイトまで)
                    static uint8_t buf[0x1000];
                    if (b == 0 || b > sizeof(buf)) break;
                    for (uint32_t i = 0; i < b; i++)
                    {
                        uint32_t word = w[pc + 2 + i / 4];
                        buf[i] = (uint8_t)(word >> ((i % 4) * 8));
                    }
                    m.WriteBytes(x + offset, buf, b);
                    break;
                }
                default:
                    return;   // F系などの未対応コード
            }

            if (isCond)
            {
                if (cond)
                {
                    if (sp < kMaxDepth) { st[sp].loop = false; st[sp].start = 0; st[sp].left = 0; sp++; }
                    else return;
                }
                else next = SkipBlock(w, n, next);
            }
            pc = next;
        }
    }
}
