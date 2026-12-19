// MH4G (JP, 000400000011D700) 用 CTRPluginFramework プラグイン
// チートデータ(cheat_data.cpp)は tools/convert.py が元のチートファイルから自動生成する。
#include <3ds.h>
#include "csvc.h"
#include <CTRPluginFramework.hpp>
#include <string>
#include <vector>

#include "gateway.hpp"
#include "cheat_data.hpp"

namespace CTRPluginFramework
{
    // ---- Gateway インタプリタ用のメモリ/キーアクセス ----
    class CtrpfBackend : public Gw::Backend
    {
    public:
        bool Read8(uint32_t a, uint8_t &v) override  { u8 t;  if (!Process::Read8(a, t))  return false; v = t; return true; }
        bool Read16(uint32_t a, uint16_t &v) override { u16 t; if (!Process::Read16(a, t)) return false; v = t; return true; }
        bool Read32(uint32_t a, uint32_t &v) override { u32 t; if (!Process::Read32(a, t)) return false; v = t; return true; }

        bool Write32(uint32_t a, uint32_t v) override
        {
            u32 cur;
            if (!Process::Read32(a, cur)) return false;   // 読めないアドレスは何もしない
            if (cur == v) return true;                    // 変化なしなら書かない(キャッシュフラッシュ回避)
            if (Process::Write32(a, v)) return true;
            return Process::Patch(a, (u32)v);             // コード領域など書込不可ページ用
        }
        bool Write16(uint32_t a, uint16_t v) override
        {
            u16 cur;
            if (!Process::Read16(a, cur)) return false;
            if (cur == v) return true;
            if (Process::Write16(a, v)) return true;
            return PatchPartial(a, 2, v);
        }
        bool Write8(uint32_t a, uint8_t v) override
        {
            u8 cur;
            if (!Process::Read8(a, cur)) return false;
            if (cur == v) return true;
            if (Process::Write8(a, v)) return true;
            return PatchPartial(a, 1, v);
        }
        bool WriteBytes(uint32_t a, const uint8_t *p, uint32_t n) override
        {
            bool same = true;
            for (uint32_t i = 0; i < n; i++)
            {
                u8 c;
                if (!Process::Read8(a + i, c)) return false;
                if (c != p[i]) same = false;
            }
            if (same) return true;
            return Process::Patch(a, const_cast<u8 *>(p), n);
        }
        bool KeysHeld(uint32_t mask) override { return Controller::IsKeysDown(mask); }

    private:
        static bool PatchPartial(uint32_t a, int size, uint32_t v)
        {
            u32 base = a & ~3u, w;
            if (!Process::Read32(base, w)) return false;
            u32 sh = (a & 3) * 8, m = (size == 1 ? 0xFFu : 0xFFFFu) << sh;
            w = (w & ~m) | ((v << sh) & m);
            return Process::Patch(base, (u32)w);
        }
    };

    // 有効なエントリが毎フレーム呼ぶ
    static void RunCheat(MenuEntry *entry)
    {
        const CheatNode *node = reinterpret_cast<const CheatNode *>(entry->GetArg());
        if (!node || node->count == 0) return;
        CtrpfBackend backend;
        Gw::Run(backend, kCheatWords + node->start, node->count);
    }

    static void BuildMenu(PluginMenu &menu)
    {
        std::vector<MenuFolder *> stack;   // stack[d] = depth d のフォルダ
        for (size_t i = 0; i < kCheatNodeCount; i++)
        {
            const CheatNode &n = kCheatNodes[i];
            if (n.depth < stack.size()) stack.resize(n.depth);

            if (n.isFolder)
            {
                MenuFolder *f = new MenuFolder(n.name, n.note);
                if (stack.empty()) menu.Append(f); else stack.back()->Append(f);
                stack.push_back(f);
            }
            else
            {
                MenuEntry *e = new MenuEntry(n.name, RunCheat, n.note);
                e->SetArg(const_cast<CheatNode *>(&n));
                if (stack.empty()) menu += e; else *stack.back() += e;
            }
        }
    }

    void PatchProcess(FwkSettings &settings)
    {
    }

    void OnProcessExit(void)
    {
    }

    int main(void)
    {
        PluginMenu *menu = new PluginMenu("MH4G3GX", 1, 3, 0,
            "MH4G(JP) ver.1.2 チートメニュー\nチートファイルから自動変換");
        menu->SynchronizeWithFrame(true);
        BuildMenu(*menu);
        menu->Run();
        delete menu;
        return 0;
    }
}
