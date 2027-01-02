# Intellivision: Plays Intellivision games on the ColecoVision, with its own controllers as the Intellivision's.
#
#   cmake -B build -G Ninja -DPICO_SDK_PATH=$HOME/pico-sdk
#   ninja -C build                     -> build/INTV.CVP
#
# and copy the .CVP into the card's /PLUGINS folder (docs/getting-started.md).
# Made by tools/new-plugin.py.
cmake_minimum_required(VERSION 3.13)
include(cmake/parrotcart.cmake)
project(intellivision C CXX ASM)
parrotcart_init()

# The same source makes the same file, whenever and wherever it's built (your
# Mac today, GitHub's release build tomorrow): __DATE__ and __TIME__ come from
# SOURCE_DATE_EPOCH, fixed here (2026-12-16).
set(BUILD_EPOCH 1797379200)
set(CMAKE_C_COMPILER_LAUNCHER ${CMAKE_COMMAND} -E env SOURCE_DATE_EPOCH=${BUILD_EPOCH})
set(CMAKE_CXX_COMPILER_LAUNCHER ${CMAKE_COMMAND} -E env SOURCE_DATE_EPOCH=${BUILD_EPOCH})

add_executable(intellivision src/main.c src/intv.c src/intvcv.c src/intvspr.c src/cart.c)
# the picture (lib/nescv, LGPL 2.1), the sound (lib/ay2sn), the Intellivoice's
# samples through the console's chip (lib/arcade's lists and DAC; the
# SP0256 itself, lib/sp0256, is in src/intv.c) and zip files
target_sources(intellivision PRIVATE ${PARROTCART_DIR}/lib/nescv/nescv.c ${PARROTCART_DIR}/lib/ay2sn/ay2sn.c
               ${PARROTCART_DIR}/lib/arcade/arclist.c ${PARROTCART_DIR}/lib/arcade/arcdac.c
               ${PARROTCART_SDK}/sdk/swzip.c)
set_source_files_properties(${PARROTCART_DIR}/lib/nescv/nescv.c src/intv.c src/intvcv.c
    PROPERTIES COMPILE_OPTIONS "-O3;-fno-data-sections")
set_source_files_properties(src/cart.c src/main.c PROPERTIES COMPILE_OPTIONS "-Os")   # (run once, or little)
target_compile_definitions(intellivision PRIVATE NESCV_FAST_KEYS NESCV_PCM NESCV_SPRITES
                           NESCV_MEMO_BITS=11)     # (half of the rows remembered: 16 KB)
parrotcart_frames(intellivision CONTROLLER2 BACK_TO_BACK)   # a whole picture every TV frame: the frame
                                  # kernel, reading the console's controller 2 too (cvf_input2);
                                  # while the Intellivoice talks, lists back to back

# The features (docs/features.md). Each one links its code, sets up the
# USB port with only what it needs, and puts its flag in the .CVP's USES:
#   PADS KEYBOARD MOUSE MIDI_IN   the USB port as a host, through a powered hub
#   MIDI_OUT                      the USB port as a MIDI device, on a computer
#   MIDI_TIMED                    with MIDI_IN or MIDI_OUT: MIDI sent on time
#   PSRAM                         the 8 MB PSRAM
#   CARD                          the card: files and saves (a plugin with
#                                 OPENS needs it to read its file)
# To add one later, add its word here and its code to src/main.c.
cvcart_features(intellivision PADS KEYBOARD PSRAM CARD)

# The plugin (docs/plugin-rules.md): the ID is yours for good; the version
# is the release's tag without its v. (NEEDS comes after BY: the release
# check, scripts/check-release.py, doesn't know NEEDS yet and reads its
# words as the field's before it.)
cvcart_plugin(intellivision ID parrotcart.intv NAME "Intellivision" VERSION 0.3.0
              BY "Parrot Cart" NEEDS /BIOS/exec.bin /BIOS/grom.bin
              ICON src/icon.txt README CART-README.md FILE INTV.CVP
              HOME /Intellivision OPENS .int .bin .rom .zip FILE_ICON src/file_icon.txt)
set_property(TARGET intellivision APPEND PROPERTY LINK_DEPENDS
             ${CMAKE_CURRENT_SOURCE_DIR}/src/icon.txt ${CMAKE_CURRENT_SOURCE_DIR}/src/file_icon.txt)
