// SPDX-License-Identifier: MPL-2.0
#ifndef CREW_CORE_CUE_HPP
#define CREW_CORE_CUE_HPP

namespace crew {

/* What the co-driver can have something to say about; the words are in
 * assets/voice/lines.txt. */
enum Cue {
  kRadioCheck,
  kBackground,
  // Moments: said at once or not at all.
  kStart,
  kMorningStart,
  kNightStart,
  // The same, when the day or the drives before are worth a word (memory.hpp).
  kBackSoon,
  kLongTime,
  kBusyDay,
  kChristmas,
  kNewYear,
  kHalloween,
  kIndependence,
  kThanksgiving,
  kOilWarm,
  kOilCold,  // high revs on cold oil
  kEngineHot,
  kOilHot,
  kHighRevs,
  kLaunch,
  kPush,  // much faster all of a sudden, on the move
  kBrake,
  kCorner,
  kBigCorner,
  kTwisty,  // one corner after the other
  kReverse,
  kMode,  // the driving mode was changed
  // Parked: the stage report, by its score...
  kReportTwo,
  kReportThree,
  kReportFour,
  kReportFive,
  kReportSix,
  kReportSeven,
  kReportEight,
  kReportNine,
  kReportTen,
  // ...and then one of these.
  kSmoother,
  kRougher,
  kSofterBrakes,
  kHarderBrakes,
  kLongestYet,
  kTenthDrive,
  kFiftiethDrive,
  kHundredthDrive,
  kFinish,
  kLongFinish,
  // Conditions: they last, and wait for a quiet moment.
  kLowFuel,
  kFreezing,
  kHotDay,
  kLongDrive,
  kTraffic,
  kWaiting,  // standing, not in Park
  kCruise,
  kSmooth,
  kCueCount  // none
};

}  // namespace crew

#endif
