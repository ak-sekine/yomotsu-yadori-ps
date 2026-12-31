# Gamma音声互換性の調査 (2026-12-31)

- Gamma: v0.1.2以降の起動成功。v0.1.6のSPU直接初期化・再生変更でも無音。別ゲーム（ゆめにっきPS1版）では音が出るとの報告。
- 音声詳細診断CHD: DMA read=1、bytes match=353/4416、MAX ENVX=0000、CTRL=C001、STAT=0000、MASTER=3FFF、VOICE=3800、PITCH=0400、ADDR=0600、CD INIT=1、TRACKS=2、CD PLAY=1。SPUもCD-DAも聞こえないとの報告。ユーザーの画面写真から数値を確認したが写真そのものは掲載しない。
- PCSX-ReARMed HLE: 同じ診断CHDで4416/4416、ENVX=7FFF、SPU PCMピーク16127、CD-DA PCMピーク6750。
- PCSX-Redux 1de8b81d (公式配布、同梱OpenBIOS): 同じ診断ディスクで4416/4416、ENVX=7FFF、STAT=0001、SDLディスク音声のSPUピーク0.6027 (float32)。このOpenBIOS環境ではCD TOC取得が0でCD-DA確認はできなかった。配布済みv0.1.6 BIN/CUEを直接起動し、コントローラ操作で序章から探索へ進み、歩行中の実PCM出力ピーク0.0797、非ゼロサンプル27512を確認。ローカル再ビルドしたEXEは配布BINのEXEとバイト一致。
- 従ってGamma固有の互換性問題が有力だが、Gamma内部の根本原因は未確定。Enhanced AudioおよびLegacy Compatibility Modeの変更結果を待つ。ソニーBIOS・著作権のある他ゲームの音声は使用していない。

追加確認: Gamma で強化されたオーディオをオフ（音量最大）、レガシー互換性の強制をオン、精密サイクルをオンとして再診断。画面の数値はすべて同一（353/4416、ENVX=0）。設定変更で改善なし。PS1ハードの再現差が有力だがGamma内部の原因は未確定。今後は他のエミュレーターと物理実機でネイティブの検証を優先する。

## 解決結果（2026-12-31 19:28 JST）
iOS版RetroArchでもv0.1.6が無音、ゆめにっきは発音。比較診断で全バイト0を確認し、旧版PCSX-ReARMed r23のインタープリターで同一の無音を再現した。SPUの有効な別名I/Oアドレスを0xbf800000から0x1f800000へ変更したv0.1.7で発音に成功し、ユーザーがRetroArchとGammaの両方で発音を確認。詳細は[修正・検証記録](spu-address-fix-v0.1.7.md)。PS1実機は未確認。
