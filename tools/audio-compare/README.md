# Gamma SPU comparison (standalone diagnostic)
2026-12-31: diagnostic only; shipping v0.1.6 unchanged. New screen plays the identical original captured sound before any DMA read, then compares sample bytes and two 64-byte deliberately nonzero patterns written with manual FIFO and DMA. Read bus timing modifies only the documented field and restores it; positive controls record byte counts, sentinel counts, sums and first mismatch independently. Write flags now checked. No proprietary BIOS or music used.

Local verification:
- PCSX-ReARMed HLE: BIN/CUE and exact CHD both boot; audio peak 16127, ENVX 7FFF; sample 4416/4416, zero count 353, A5 count 1, sum 713E1; manual 64/64, sum 820; DMA 64/64, sum 2020. Both write/read completion flags 1. Screen visually verified.
- PCSX-Redux 1de8b81d + OpenBIOS: BIN/CUE same byte and ENVX results, PCM float peak 0.60271007. No retail PS1 or Gamma testing of this comparison yet.
- CHD verified by chdman. SHA256 28db3570b5a569cf01e0b6692ce76bb60a93c53c95e2715975651c90af8a957c.

Original Gamma score 353/4416 equals the number of source zeros; this suggests but does not prove a fully zero readback. If later user wants to continue, one run of this disc can distinguish (a) audible before read (b) write/read completion but zero/sentinel counts (c) manual vs DMA pattern results. Do not treat a failed read as proof of write failure. 2026-12-31 19:10 JST: User confirmed the published v0.1.6 is silent in iPhone RetroArch with PCSX ReARMed, while Yume Nikki PS1 is audible there. This diagnostic is separate from the game; no shipping game changes. Request one RetroArch check to isolate transfer from playback.
