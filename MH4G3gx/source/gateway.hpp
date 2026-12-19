// Gateway(3DS) チートコード インタプリタ。CTRPFにも依存しない純C++なのでPCでテストできる。
#pragma once
#include <cstdint>
#include <cstddef>

namespace Gw
{
    struct Backend
    {
        virtual ~Backend() {}
        virtual bool Read8(uint32_t addr, uint8_t &v) = 0;
        virtual bool Read16(uint32_t addr, uint16_t &v) = 0;
        virtual bool Read32(uint32_t addr, uint32_t &v) = 0;
        virtual bool Write8(uint32_t addr, uint8_t v) = 0;
        virtual bool Write16(uint32_t addr, uint16_t v) = 0;
        virtual bool Write32(uint32_t addr, uint32_t v) = 0;
        virtual bool WriteBytes(uint32_t addr, const uint8_t *p, uint32_t n) = 0;
        // 指定キーがすべて押されているか(Gatewayのキービット)
        virtual bool KeysHeld(uint32_t mask) = 0;
    };

    // Cスタイルのループ回数: "C0000000 N" は本体を N+1 回実行する(要実機確認)
    static const uint32_t kLoopExtra = 1;

    // words: (上位, 下位) の32bit組が連続した配列, nwords は要素数(偶数)
    void Run(Backend &m, const uint32_t *words, size_t nwords);
}
