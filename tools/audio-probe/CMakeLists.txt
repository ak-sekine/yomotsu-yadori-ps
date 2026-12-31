cmake_minimum_required(VERSION 3.21)
project(audio_probe LANGUAGES C ASM)
psn00bsdk_add_executable(probe GPREL main.c)
psn00bsdk_add_cd_image(disc yomotsu-audio-probe iso.xml DEPENDS probe system.cnf)
