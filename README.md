# 黄泉津宿り — PlayStation 版

初代 PlayStation（PS1）向けの3Dホラーアドベンチャー。ゲームボーイ版とは別のリポジトリで開発する。

**v0.1.7 試作**：PS1用 BIN/CUE を [ダウンロード](dist/yomotsu-yadori-ps-v0.1.7.zip) し、展開した同じディレクトリの `.cue` を PS1 エミュレーターで開く。BIOSが必要なエミュレーターでは自分で用意した正規のBIOSを使う。本配布物にBIOS・ソニーのライセンスデータは含まない。

GammaなどのCHD対応エミュレーター用：[CHD単体のダウンロード](dist/yomotsu-yadori-ps-v0.1.7.chd)。同じPS1ディスクをCHDに変換したもの。v0.1.1 で起動パスを修正、v0.1.2 のDMA転送で Gamma 起動成功・無音との報告。v0.1.3 ではSPUの64バイトFIFO転送を1ブロックごとに同期し、状態フラグを待ち続けない方法に変更。PCSX-ReARMed（HLE）で起動・操作・効果音を確認済み。Gamma・iOS版RetroArchでv0.1.6は無音。v0.1.4 では近接面の分割とカメラ空間クリッピングで斜めから見た扉等の歪みを軽減。v0.1.5 では漢字表記、×決定・○キャンセル、○を押しながらダッシュ（通常歩行は体力消費なし）。v0.1.6 では部屋拡大、調べる対象の3D配置、アナログ視点操作、扉の開閉、SPU初期化の見直し。v0.1.7 はSPUのI/Oアドレス指定を変更し、旧版PCSX-ReARMedで無音から発音に改善することを確認（[調査記録](docs/spu-address-fix-v0.1.7.md)）。2026-12-31、iPhoneのRetroArch（PCSX ReARMed）とGammaの両方で修正版の発音を確認。PS1実機は未確認。ZIPをそのまま取り込む必要はない。

![PS1上で実行した母屋の廊下](docs/screenshot-corridor.png)

## 基本仕様

- 320×240、PS1 GPUのテクスチャ付きポリゴン。床・天井・壁・扉・襖はワールド座標で定義し、固定小数点のカメラ変換、透視投影、近面/画面クリップ、深度順描画で描く。背景の切り替えやレイキャストではない。
- 主人公は連続座標を持ち、自由歩行、斜め歩行、方向転換、横移動、走行が可能。元のマスデータは建築・衝突・敵経路のために残すが、プレイヤーはマス単位では移動しない。部屋は1536×1536ワールド単位、通路幅は920単位で、部屋を広くした。
- 母屋、客室棟、厨房棟、旧館、見送り棟。GB版と同じ322区画・87室の間取り・4対象／室、3つの封印品と送り火の進行、任意の鍵付き押入れ、客との交換を移植。
- 悪霊の徘徊、視線・物音・追跡、隠れる、体力、水晶玉、距離に応じた心音、日記帳による記録とゲームオーバー時の復帰。母屋は安全。
- PS1のSPUで心音・足音・戸・捕縛効果音を鳴らす。ブラウザの追加実装には依存しない。

## 操作

| ボタン | 内容 |
| --- | --- |
| 十字キー ↑↓ | 前進・後退（押している間連続移動） |
| 十字キー ←→ | 視点の左右回転 |
| L1 / R1 | 左右への平行移動（デジタルパッド用） |
| L2 / R2 | 視点の上下（デジタルパッド用） |
| ○ + 移動 | ダッシュ（体力を消費） |
| 左スティック | 前後・左右へアナログ移動 |
| 右スティック | 左右回転・上下の視点移動 |
| × | 視線を合わせた対象を調べる・扉開閉・棟移動・決定 |
| ○ | キャンセル・メッセージ送り |
| □ | 道具一覧 |
| SELECT | 現在の棟の地図 |
| START | ポーズ |

中央の照準を家具や扉に合わせると、対象名／開閉操作が表示される。×で直接調べる、または扉を開閉する。各棟の境界は従来どおり×で移動する。室内の道具は□から選んだあと対象を選ぶ。押入れから出るのも×。
母屋開始室の机で日記帳を調べると記録できる。

## ビルド

[PSn00bSDK v0.24](https://github.com/Lameguy64/PSn00bSDK/releases/tag/v0.24) と CMake 3.21 以上、Ninja を使う。
LinuxではSDKのアーカイブを展開して `SDK` をそのトップディレクトリに設定する。

```sh
export SDK=/path/to/PSn00bSDK-0.24-Linux
export PATH="$SDK/bin:$PATH"
cmake -G Ninja -S . -B build \
  -DCMAKE_TOOLCHAIN_FILE="$SDK/lib/libpsn00b/cmake/sdk.cmake" \
  -DPSN00BSDK_TC="$SDK" -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

出力：`build/yomotsu-yadori-ps.bin` / `build/yomotsu-yadori-ps.cue` および `build/yomotsu.exe`。
SDKや商用BIOSは同梱しない。公式出荷機の無改造CD起動を保証しない。

マップ、文字、素材の変換済みデータは `src/data.c` に保持。生成元を変更したときは Pillow と Noto Sans CJK JP（Debian の `fonts-noto-cjk`）を用意し、`python3 tools/generate.py` を実行する。
効果音の再生成は `python3 tools/generate_sfx.py`。

## 検証と試作の限界

- ディスクの厳密な起動パス、ISO9660 root directory、PS-X EXEの一致を tests/test_disc.py で検証する。v0.1 の誤った2区切りを再現し、v0.1.1で解消を確認。

- ホスト側のゲームロジックテスト：全4探索棟の必須道具・送り火、ゲート解放、任意交換、キャンセル、押入れ、記録/復帰、連続移動。
- PS1エミュレーター（PCSX-ReARMed、内蔵HLE BIOS）：実行形式のCD起動、タイトル、序章、回転・自由移動、室内から廊下への扉通過、母屋から客室棟、地図、SPU出力、日記の記録およびエミュレーター内リセットからの再開。スモークテストではRAMを読み取るのみで書き換えない。
- iOS上のRetroArch（PCSX ReARMed）・Gammaでv0.1.7の起動・発音をユーザーが確認。完全な通しプレイ、物理実機、電源断/アプリ終了後のメモリーカード永続化および実機フレームレートは未確認。
- 今後：ポリゴンモデル・室内家具・人物演出の精緻化、遠近ソート・照明と空間設計の改善、ゲームバランス調整、BGM、セーブ互換性の検証。現段階ではGB版の冒険フローの移植を優先し、完成したリメイクではない。

ホスト側の検証：`cc -O2 tests/test_game.c src/game.c src/data.c -o /tmp/yom-test && /tmp/yom-test`。
エミュレーター検証：`python3 tests/emulator_smoke.py /path/to/pcsx_rearmed_libretro.so build/yomotsu-yadori-ps.cue /tmp/ps-test`。

原作・素材・ライセンスは [出典記録](docs/sources.md) を参照。
