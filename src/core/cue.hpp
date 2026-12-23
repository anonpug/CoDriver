// SPDX-License-Identifier: MPL-2.0
#ifndef CREW_CORE_CUE_HPP
#define CREW_CORE_CUE_HPP

namespace crew {

/* What the co-driver can have something to say about; the words are in
 * assets/voice/lines.txt. */
enum Cue {
  kRadioCheck,
  kBackground,
  kOilWarm,
  kOilCold,  // high revs on cold oil
  kStart,
  kLaunch,
  kBrake,
  kCorner,
  kBigCorner,
  kSmooth,
  kFinish,
  kCueCount  // none
};

}  // namespace crew

#endif
