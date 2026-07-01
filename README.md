# EMUZ80_RP2040_PCB_MEZV20_Firmware(V30ブランチ)

![EMUZ80_RP2040_PCB_MEZV20](./img/img1.jpg)

@tendai22plus さんの **EMUZ80_RP2040_PCB** と @S_Okue さんの **MEZV20** を使って、Z80 DIP40の信号を組み替え **NEC uPD70116 (V30)** を動作させることができます。

作者: @DragonBallEZ

## 概要

秋月電子通商 AE-RP2040で V30 (uPD70116) が動作する EMUZ80_RP2040_PCB用のファームウェアです。

- NEC V30 (uPD70116 / 8086互換) が Z80ピン変換アダプタ経由で動作します。
- RP2040 が 64KB RAM と i8251 互換 USART (0x0000 データ / 0x0001 コントロール) をエミュレート
- RP2040 デュアルコア + 直接 SIO アクセスによる高速バスエミュレーション
- USB CDC (stdio_usb) 経由でシリアルをブリッジ
- Nascom BASIC (x86版 @0x8000) + Universal Monitor (unimon @0xC000) を標準搭載  
**現在 unimonは動作しません、BASICはROMデータにパッチを当てています**
- システムクロック コア電圧ブースト、オーバークロック対応（デフォルト 288MHz）
- PWM による CPU クロック出力（デフォルト 8MHz）

## 対象ハードウェア

- NEC uPD70116 (V30)
- 秋月電子通商 AE-RP2040
- @tendai22plus さん作 EMUZ80_RP2040_PCB
- @S_Okue さん作 MEZV20 (V20/V30 用 Z80 DIP40 アダプタ)

## ピン割り当て

| GPIO | 信号    | 方向     | 説明                              |
|------|---------|----------|-----------------------------------|
| 0    | IO/M#   | IN       | Memory / I/O セレクト             |
| 1    | /WR     | IN       | Write strobe                      |
| 2    | /RD     | IN       | Read strobe                       |
| 3    | S_LG    | OUT      | (S/LG 信号)                       |
| 4    | UBE     | IN       | (UBE# 信号)                       |
| 8-15 | AD8-AD15 | IN/OUT  |  multiplexed アドレス/データ上位   |
| 16-23| AD0-AD7 | IN/OUT   |  multiplexed アドレス/データ下位   |
| 24   | NMI     | OUT      | Non-Maskable Interrupt            |
| 25   | RESET   | OUT      | リセット                          |
| 26   | READY   | OUT      | READY (LでWAITアサート)           |
| 27   | INT     | OUT      | Interrupt                         |
| 28   | CLK     | OUT (PWM)| V20 用クロック                    |
| 29   | ASTB    | IN       | Address Strobe (ADバス用)         |

## 回路図
![回路図1](./img/img2.png)
![回路図2](./img/img3.png)

## ビルド方法

### 必要環境
- Raspberry Pi Pico SDK (2.2.0 推奨)
- CMake + Ninja または Make
- ARM GCC ツールチェイン

### ビルド手順 (例: Windows + VS Code + Pico Extension)

```powershell
# このディレクトリで
mkdir build
cd build
cmake ..
ninja   # または make
```

ビルド成果物:
- `EMUZ80_RP2040_PCB_MEZV20_Firmware.uf2`
- `.hex`, `.bin`, `.elf` なども生成されます

ボードの BOOTSEL ボタンを押しながら USB 接続 → UF2 をドロップして書き込み。

## 使い方

1. ファームウェアを書き込む
2. USB シリアルでターミナル接続（例: Tera Term, PuTTY, minicom）
3. 任意のキーを押してブート
4. デフォルトで ROM (Nascom BASIC x86 / unimon) が起動します

**終了方法**: `Ctrl + \` (0x1C) を送信

### 設定変更（上級者向け）
`EMUZ80_RP2040_PCB_MEZV20_Firmware.c` 冒頭の
```c
#define TARGET_SYS_CLK_KHZ 288000
```
と
```c
#define V20_CLK_HZ 8000000      // 8MHz
```
を編集して再ビルド。

## 実行例

![実行例](./img/img4.png)

## ファイル構成

- `EMUZ80_RP2040_PCB_MEZV20_Firmware.c` - メイン（C言語版 / 推奨）
- `EMUZ80_RP2040_PCB_MEZV20_Firmware.py` - MicroPython 参考実装(V20)
- `rom.c` / `rom.h` - ROMイメージ (Nascom BASIC x86 + Universal Monitor)
- `CMakeLists.txt` - Pico SDK 用ビルド設定

## 謝辞

- **電脳伝説さん(@vintagechips)さん** — EMUZ80の作者
- **@tendai22plus さん** — EMUZ80_RP2040_PCB の作者
- **@S_Okue さん** — MEZV20 / Nascom BASIC x86 の作者
- **Grant Searle さん** - Microsoft Nascom BASICのリメイク版 作者
- **@electrelic さん** - Universal Monitor (unimon) 作者
- Raspberry Pi Foundation / Pico SDK チーム
- EMUZ80 シリーズおよび x86/V20 関連の先駆的なプロジェクトに貢献された方々

## ライセンス

MIT License

Copyright (c) 2026 DragonBallEZ

詳細は [LICENSE](LICENSE) を参照してください。  
**※各プロジェクトのライセンスは各々個別にご確認下さい。**
