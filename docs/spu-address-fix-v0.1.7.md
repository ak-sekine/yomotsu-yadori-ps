# v0.1.7 SPU access compatibility

2026-12-31. iPhone PCSX ReARMed (RetroArch) played Yume Nikki PS1 but v0.1.6 had no sound. Standalone comparison disc c90b0bc9: sample DMA write/read completion 1/1 but 4,416 zeros, 353/4416 match, ENVX=0000, SPU status 0000. Manual and DMA pattern tests each returned 64 zeros, no match. Gamma earlier showed identical sample match. This confirms not a media-volume/global audio issue.

## Reproduction and source
[PCSX-ReARMed r23 psxhw.c](https://github.com/notaz/pcsx_rearmed/blob/r23/libpcsxcore/psxhw.c) switches on a masked address but its default SPU branch compares the original address against 0x1f801c00–0x1f801dff. The [PSn00bSDK v0.24 definitions](https://github.com/Lameguy64/PSn00bSDK/blob/v0.24/libpsn00b/include/hwregs_c.h) use IOBASE 0xbf800000. [PSYQo common SPU definitions](https://github.com/pcsx-redux/nugget/blob/main/common/hardware/spu.h) use the physical alias 0x1f801c00 etc. Both aliases are valid PS1 hardware addresses; older interpreter default comparisons can miss the uncached alias, while modern implementations handle it. This is a proven failure mechanism on r23; exact iOS core version/internal mechanism is not yet confirmed.

Built original r23 x86-64 interpreter from the source tag (only build compatibility changes: omit CHD dependency for CUE, -fcommon, and a frontend read-only RAM inspection accessor). Standalone comparison reproduced all iPhone result fields and audio peak 0. Actual previously distributed v0.1.6 BIN (SHA256 1db6fbd4731263b73ca66f687328f8535a2a4445773e54bd6970858b3a061b65) also played through to the guest wing with audio peak 0.

Fix: redefine IOBASE to 0x1f800000 only in native sound.c, preserving every sample and gameplay behavior. The same r23 interpreter boot and gameplay passed with actual nonzero PCM peak 4380, diary save/reset, doors, sprint. Recent PCSX-ReARMed HLE verifies BIN/CUE and CHD, PCM peak 3627, analog movement/right stick, doors, diary, map, rotations, progression; host game test, 348/348 object targets, ISO and PS-X EXE integrity passed. Original PS1 hardware has not been tested. No Web-side audio changes.

CHD SHA256 8c91c617a8c44762a23267a4f7423bd8c14fcf2acf1ce4bbc110a790162be3bd (chdman verify passed).
ZIP SHA256 ebe9726173e7ec04daa1617d5f3a87009ff9ceaf3dcf2e77f4945dfe90f55b4b.
BIN SHA256 11a908a0d5c48bc1011534f4182f41b232e93517945876fdf9d93e43866288e6.

## iPhone acceptance
2026-12-31 19:28 JST: User confirmed that audio now plays on both iOS RetroArch (PCSX ReARMed) and Gamma using v0.1.7. This verifies the reported no-audio issue is resolved on both tested iOS configurations. The exact internal Gamma implementation is not independently established. No claim of a full playthrough or physical PS1 hardware verification.
