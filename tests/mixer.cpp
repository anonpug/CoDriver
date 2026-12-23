// SPDX-License-Identifier: MPL-2.0
/* The SDK's audio mixer, as nbt-runner runs it in the car: mixer <address>.
 * With NBT_MIX_CAPTURE its sound goes to a file. One line of it is corrected:
 * see MIXER_FIX in the Makefile. */
#include "nbt/app/audio_mix.hpp"
int main(int argc, char** argv) {
  return argc == 2 ? nbt::app::mix_serve(argv[1], 20000) : 2;
}
