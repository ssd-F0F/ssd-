// PC上での単体テスト: g++ -std=c++11 -I source tests/test_gateway.cpp source/gateway.cpp source/cheat_data.cpp
#include "gateway.hpp"
#include "cheat_data.hpp"
#include <map>
#include <vector>
#include <cstdio>
#include <cstdlib>

struct Mock : Gw::Backend
{
    std::map<uint32_t, uint8_t> mem; uint32_t keys = 0; bool strict = true;
    bool has(uint32_t a, int n) { for (int i = 0; i < n; i++) if (!mem.count(a + i)) return false; return true; }
    void put(uint32_t a, uint32_t v, int n) { for (int i = 0; i < n; i++) mem[a + i] = (v >> (8 * i)) & 0xFF; }
    uint32_t get(uint32_t a, int n) { uint32_t v = 0; for (int i = 0; i < n; i++) v |= (uint32_t)mem[a + i] << (8 * i); return v; }
    bool Read8(uint32_t a, uint8_t &v) override { if (!has(a, 1)) return false; v = get(a, 1); return true; }
    bool Read16(uint32_t a, uint16_t &v) override { if (!has(a, 2)) return false; v = get(a, 2); return true; }
    bool Read32(uint32_t a, uint32_t &v) override { if (!has(a, 4)) return false; v = get(a, 4); return true; }
    bool Write8(uint32_t a, uint8_t v) override { if (!has(a, 1)) return false; put(a, v, 1); return true; }
    bool Write16(uint32_t a, uint16_t v) override { if (!has(a, 2)) return false; put(a, v, 2); return true; }
    bool Write32(uint32_t a, uint32_t v) override { if (!has(a, 4)) return false; put(a, v, 4); return true; }
    bool WriteBytes(uint32_t a, const uint8_t *p, uint32_t n) override { if (!has(a, n)) return false; for (uint32_t i = 0; i < n; i++) mem[a + i] = p[i]; return true; }
    bool KeysHeld(uint32_t m) override { return (keys & m) == m; }
    void map(uint32_t a, uint32_t n) { for (uint32_t i = 0; i < n; i++) mem[a + i] = 0; }
};

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
static void run(Mock &m, std::vector<uint32_t> c) { Gw::Run(m, c.data(), c.size()); }

int main()
{
    { // 書き込み + オフセット
        Mock m; m.map(0x1000, 0x100);
        run(m, { 0x00001000, 0x11223344, 0x10001010, 0xAABB1234, 0x20001020, 0xFFFFFF99 });
        CHECK(m.get(0x1000, 4) == 0x11223344); CHECK(m.get(0x1010, 2) == 0x1234); CHECK(m.get(0x1020, 1) == 0x99);
        run(m, { 0xD3000000, 0x00000100, 0x00000F00, 0xCAFEBABE }); // offset=0x100 → 0x1000
        CHECK(m.get(0x1000, 4) == 0xCAFEBABE);
    }
    { // 条件(32bit): 等しい/等しくない + D0
        Mock m; m.map(0x2000, 0x100); m.put(0x2000, 5, 4);
        run(m, { 0x50002000, 5, 0x00002010, 1, 0xD0000000, 0, 0x00002020, 2 });
        CHECK(m.get(0x2010, 4) == 1); CHECK(m.get(0x2020, 4) == 2);
        run(m, { 0x50002000, 6, 0x00002030, 1, 0xD0000000, 0, 0x00002040, 2 });
        CHECK(m.get(0x2030, 4) == 0); CHECK(m.get(0x2040, 4) == 2);
        // ネスト: 外側が偽なら内側のD0もまとめて飛ばす
        run(m, { 0x50002000, 6, 0x40002000, 1, 0x00002050, 7, 0xD0000000, 0, 0x00002060, 8, 0xD0000000, 0, 0x00002070, 9 });
        CHECK(m.get(0x2050, 4) == 0); CHECK(m.get(0x2060, 4) == 0); CHECK(m.get(0x2070, 4) == 9);
    }
    { // 16bit条件(マスク付き)
        Mock m; m.map(0x3000, 0x100); m.put(0x3000, 0x0001, 2);
        run(m, { 0x90003000, 0x00010000, 0x00003010, 1 });        // (0x1 & ~1)==0 → 真
        CHECK(m.get(0x3010, 4) == 1);
        run(m, { 0x90003000, 0x00000000, 0x00003020, 1 });        // 1==0 → 偽(D2なしで末尾まで)
        CHECK(m.get(0x3020, 4) == 0);
        run(m, { 0x70003000, 0x00000002, 0x00003030, 1 });        // 1<2 → 真
        CHECK(m.get(0x3030, 4) == 1);
    }
    { // B: ポインタ読み出し / 失敗時はD2まで飛ばす
        Mock m; m.map(0x4000, 0x20); m.map(0x5000, 0x100); m.put(0x4000, 0x5000, 4);
        run(m, { 0xB0004000, 0, 0x00000010, 0x1234, 0xD2000000, 0, 0x00004010, 0x77 });
        CHECK(m.get(0x5010, 4) == 0x1234); CHECK(m.get(0x4010, 4) == 0x77);
        m.put(0x4000, 0, 4); // ヌルポインタ → オフセット0 で [0x10] は書けない(安全)
        Mock n; n.map(0x4000, 0x20); n.put(0x4000, 0x5000, 4);
        run(n, { 0xB0009999, 0, 0x00004000, 0x55, 0xD2000000, 0, 0x00004010, 0x66 }); // B失敗
        CHECK(n.get(0x4000, 4) == 0x5000); CHECK(n.get(0x4010, 4) == 0x66);
    }
    { // データレジスタ: D5/D4/D6/D9/DC
        Mock m; m.map(0x6000, 0x100);
        run(m, { 0xD3000000, 0x6000, 0xD5000000, 0x10, 0xD4000000, 0x05, 0xD6000000, 0x00, 0xD6000000, 0x00 });
        CHECK(m.get(0x6000, 4) == 0x15); CHECK(m.get(0x6004, 4) == 0x15);
        run(m, { 0xD3000000, 0, 0xD9000000, 0x6000, 0xD4000000, 1, 0xD6000000, 0x6010 });
        CHECK(m.get(0x6010, 4) == 0x16);
        run(m, { 0xD3000000, 0x6000, 0xDC000000, 0x20, 0x00000000, 0xABCD });
        CHECK(m.get(0x6020, 4) == 0xABCD);
    }
    { // ループ: C ... D1 (N+1回) と D2 で閉じるループ
        Mock m; m.map(0x7000, 0x100);
        run(m, { 0xD3000000, 0x7000, 0xD5000000, 1, 0xC0000000, 3, 0xD6000000, 0, 0xD1000000, 0 });
        CHECK(m.get(0x7000, 4) == 1); CHECK(m.get(0x700C, 4) == 1); CHECK(m.get(0x7010, 4) == 0);   // 4回書く
        Mock k; k.map(0x7000, 0x100);
        run(k, { 0xD3000000, 0x7000, 0xD5000000, 2, 0xC0000000, 1, 0xD6000000, 0, 0xD2000000, 0 });
        CHECK(k.get(0x7000, 4) == 2); CHECK(k.get(0x7004, 4) == 2); CHECK(k.get(0x7008, 4) == 0);   // 2回
    }
    { // キー条件(DD)
        Mock m; m.map(0x8000, 0x100);
        std::vector<uint32_t> c = { 0xDD000000, 0x00000220, 0x00008000, 1, 0xD2000000, 0 };
        m.keys = 0x200; run(m, c); CHECK(m.get(0x8000, 4) == 0);
        m.keys = 0x220; run(m, c); CHECK(m.get(0x8000, 4) == 1);
    }
    { // E パッチ(リトルエンディアン、非4バイト長)
        Mock m; m.map(0x9000, 0x40);
        run(m, { 0xE0009000, 0x0A, 0x04030201, 0x08070605, 0x0C0B0A09, 0x00000000 });
        CHECK(m.get(0x9000, 4) == 0x04030201); CHECK(m.get(0x9008, 2) == 0x0A09); CHECK(m.get(0x900A, 1) == 0);
        // 偽条件の中のEパッチは、データ行をオペコードと誤解せずに飛ばす
        run(m, { 0x50009000, 0xFFFFFFFF, 0xE0009020, 0x08, 0xD0000000, 0x00000000, 0xD0000000, 0, 0x0000902C, 0x42 }); // データ行がD0に見えても飛ばす
        CHECK(m.get(0x9020, 4) == 0); CHECK(m.get(0x902C, 4) == 0x42);
    }

    // 生成された全チートをメモリ全域マップのモックで実行(無限ループ/クラッシュしないこと)
    {
        size_t entries = 0;
        for (size_t i = 0; i < kCheatNodeCount; i++)
        {
            if (kCheatNodes[i].isFolder) continue;
            Mock m; m.keys = 0xFFFFFFFF; m.map(0x0, 0x10); // ほぼ未マップ
            Gw::Run(m, kCheatWords + kCheatNodes[i].start, kCheatNodes[i].count);
            entries++;
        }
        printf("smoke: ran %zu generated entries\n", entries);
    }
    printf(fails ? "FAILED (%d)\n" : "ALL TESTS PASSED\n", fails);
    return fails ? 1 : 0;
}
