# 制作・出典

- 原作：[黄泉津宿り（GB版）](https://github.com/ak-sekine/yomotsu-yadori/tree/a07c344242721a4a91b2f095ebabed8ccb7dd4ff)（2026-12-29 のコミット）。所有者の同一作品の移植。tools/stages.py と tools/puzzles.py を引き継ぎ、tools/generate.py がワールド座標、扉リンク、室内対象・台詞をCデータへ変換した。docs/gb-story-reference.md と docs/gb-visual-reference.md は原作時点の参考資料であり、PS版の操作仕様ではない。
- 画像は同じ原作リポジトリの assets/views/ の作者制作素材を64×64へ切り出したもの。inn-photo-atlas（塗壁、腰板、床、畳、棚、机、甕、灯籠）、inn-detail-atlas（天井）、ryokan-fusuma-reference、wooddoor-photo、closet-photo、shoji-window-photo、spirit-closeup-photo、intro-host-photo、old-guest-photo を使用した。色調を暖色に調整し、16色パレットへ量子化。ゲーム中はPS1 GPUが実際の壁面/物体ポリゴンに貼る。市販ゲームの素材は使用していない。
- 日本語フォントは [Noto Sans CJK](https://github.com/notofonts/noto-cjk)、SIL Open Font License 1.1。Debian fonts-noto-cjk の NotoSansCJK-Regular.ttc（日本語 index 0）、14pxを16×16の1bit字形へラスタライズ。配布元の著作権とライセンスは assets/NOTO-LICENSE.txt。
- 音は tools/generate_sfx.py が独自合成しPS1 SPU形式ADPCMへ変換した。市販作品・録音・音楽データは使用しない。この試作にはBGMなし。
- 開発基盤：[PSn00bSDK v0.24](https://github.com/Lameguy64/PSn00bSDK/releases/tag/v0.24)（SDK Linux ZIP SHA-256 5ada7c9478d795b22bde96ee23d6869290c14a740bcde3d57c01c342a26ded35）。SDKの公開ヘッダー、API、資料とサンプルの描画・音声APIの用法を参照し、ゲームコードは新規に実装した。SDK自体に付属するライセンスは [SDKリポジトリ](https://github.com/Lameguy64/PSn00bSDK/tree/v0.24) を参照。
- 検証用エミュレーター：[PCSX-ReARMed](https://github.com/libretro/pcsx_rearmed) のLibretro Linux x86_64 core。内蔵HLE BIOSを用いた。ゲームには同梱しない。
