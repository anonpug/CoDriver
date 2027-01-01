<!-- SPDX-License-Identifier: MPL-2.0 -->
# Changelog

Before 0.0.7 its name was Crew Chief. The temperatures and the fuel level were confirmed in one car (a 2017 340i) with 0.0.7.

## 1.0.3

Fixes from a long check on a desktop: thousands of simulated drives, over a hundred hours on a fast clock, and every line on every screen size. His lines, the settings and the buttons are the same as before.

What he says, and when:

- Fixed: "Still red!" and the like came while rolling along in a jam. Now the car has to stand for over a minute.
- Fixed: a remark about traffic could come when the road was free again, or after parking in several goes.
- Fixed: "another hour" could come twice, or long after the hour. What happened while he had to be quiet (an hour, midnight, a full tank) is no longer told later.
- Fixed: "a full tank" came after a little fuel too. Now the tank has to hold 35 liters (9 gallons) or more.
- Fixed: "Smoother than last time" could follow a drive that was only better than the average, and the longest drive was forgotten after thirty others.
- Fixed: the greeting for a holiday, a Monday or a Friday could come again after a stop on a drive of under a minute.
- Fixed: the remark about the third hard stop could come at the fourth, praise for a smooth stretch right after high revs, and the one about a long straight after a corner.
- The remarks about a drive in the dark start at ten in the evening instead of nine, when it is still light in summer, and end at four.
- Fixed: in a car whose speed reading goes with the engine, a drive could end without its report.

Sound:

- Fixed: when the head unit had lost its power in the middle of a line, that line could come back on the screen on the next drive, unheard, and keep him silent meanwhile.
- Fixed: when he was started again in the middle of a line, the next one could cut off its end.

On the screen:

- Fixed: a second push on his entry in iDrive, while he opened or came back, also pressed the button that the cursor was on. It could skip his welcome for good, or make him quiet until Park.
- Fixed: some words did not fit on an 800x480 screen, and the Journal could split a number over two lines.
- The times in the Journal and on the phone page follow the car's clock. They came from the head unit's own, which can be in another time zone (not checked in a car).
- Car test shows the car's own number for a value it can't use, instead of a piece of the raw text.

## 1.0.2

- Built on NBT App SDK 0.29.2 (1.0.0 had 0.24.1). Tested on a desktop; the checks in the car were with 0.1.2, which 1.0.0 is.
- Fixed: a finger that stayed on a button for a second or longer did nothing. Now it presses it.
- Fixed: "Talk in 30 s" counted down although he wasn't running and nobody would talk. It is grey then, and says why.
- When NBT Manager gives him no car data, the first page and the phone page say so instead of "Listening".
- With Talk off, the first page says why he is silent. Quiet is grey when there is nothing to make quiet.
- The first page says "Last said" instead of "Just said", with the time beside it.
- Last drive's Back is as wide as the numbers above it.
- His lines and when he says them, the settings and what he remembers are the same as before.

1.0.1 was a test build and was not released.

## 1.0.0

- The first version for the NBTFoundry catalog. The app is the same as 0.1.2.
- Confirmed in the same car with 0.1.2: it starts up normally, one press of BACK leaves it, the favorite keys keep working, and he gets along with navigation and phone calls.

## 0.1.2

- New look, built around him: he sits on the first page in his helmet and says his lines in a speech bubble. His eyes are shut while he is quiet, and the helmet is grey when he isn't running.
- His words are larger, the bubble lights up while he talks, and all buttons are larger.
- Last drive has its smoothness as a dial, with the drives before under it.
- The Journal shows two more lines at a time, with the whole of the chosen one beside the list.
- Talk again is lit while he is quiet, so that you see why he says nothing.
- A welcome the first time the app is opened (once after this update too): he introduces himself, which tests the sound, and asks for Start with the car. Six new lines.
- The other lines and when he says them, the settings and the buttons stayed as they were.

## 0.1.1

- 263 more 18+ lines, 567 in all, in every situation he comments on. The regular lines and all else stay as they were.

## 0.1.0

- New setting "18+ lines", off by default: 304 lines with swearing and sex jokes, in the same voice, in place of the regular ones.
- With it on he also says something when nothing has been worth a word for a few minutes on the move. With it off he keeps to the regular lines.
- Fixed: Quiet from an earlier drive could silence a later one after the head unit had restarted.
- Fixed: when the car gave no sideways readings on a drive, he said something out of place on parking instead of his last words.
- Fixed: with "warnings only", filling up could keep back the ice warning.
- Fixed: a history of drives that could not be read at first, but could later, was set aside; now the new drives are added to it.
- Fixed: a remark about traffic or a long straight could keep back others that were due.

## 0.0.10

- A history of drives that cannot be read never replaces an earlier one kept aside (`drives.unread`, `drives.unread.2` and so on), and is never written over when it cannot be set aside.
- A drive that cannot be saved is tried again, and a journal that cannot be read is no longer emptied when it is trimmed.
- Tapping Quiet cannot be lost to the next request, and it clears the countdown and any line still waiting on the screen.
- A drive after the car slept is saved without a date until the clock is heard, instead of with the last drive's.
- No smoothness score when the car never gave the sideways readings, since the corners were not counted.
- The screen says "Not confirmed" instead of "Just said" when it cannot tell that you heard a line.
- The app's screen notices within a second when he has stopped in the background, instead of after up to half a minute.
- A line still waiting to be said is dropped when another screen covers CoDriver.
- The Journal shows the date with each line, and no longer records temperatures, fuel and other single car readings. The summary line of each drive stays.
- Damaged saved files are rejected, and the Journal's cursor tells apart the same words on two days.

## 0.0.9

- After the car has slept, he no longer goes by the clock from before, which could get the first words of a drive wrong.
- Quiet, and Talk off, also call off a test sentence that is still to come.
- A waiting "oil's warm" is dropped when the oil can no longer be seen to be warm.
- The screen and the background stay silent rather than talk over each other when one cannot tell the other.
- A history of drives that cannot be read is kept as `drives.unread` instead of being written over.
- The phone page says so when he has stopped, the Journal's cursor stays on its line, and no countdown shows for a test that could not be asked for.

## 0.0.8

- A press of BACK leaves CoDriver from its first page, without holding it. On the other pages it goes back one. He finishes his sentence, and in the background he stays.
- A firm, longer press of BACK (0.4 to 1.4 seconds) was ignored. Now it counts like a short one.
- iDrive's favorite keys 1 to 8 keep working while CoDriver is on the screen. This needs NBT Manager 0.57.

## 0.0.7

- The new name, CoDriver. For NBT Manager it is a new app: uninstall Crew Chief, or both will talk. Settings do not move over.
- New screens: his words large with the shape of his voice, gauges beside them, a page for the last drive and one for the test in the car.
- Fixed: the end of a line could be cut. A line now goes to the mixer as a whole, with a short silence behind it, and what
  the mixer throws away is said again from the last pause.
- New moments: a third big stop, back and forth into a parking space, turning round, crawling along, a full tank, midnight,
  a very short drive, Monday mornings, Friday afternoons, Valentine's Day and April Fools' Day.
- New: the setting Units, imperial or metric, for the screen and for what he says.
- New: a stage report when you park, his memory of earlier drives, moods (cheeky, hyped, calm), a page in NBT Manager's phone app, and 531 lines instead of 85, with rare ones and some for holidays.
- A new voice, like an excited race commentator, without the sound of an intercom.
- When something cuts him off, he is ready again after ten seconds instead of a minute, so a warning is repeated sooner.

## 0.0.6

- Nothing is locked while the car moves: every button and page works.
- The app and its background service never talk at the same time. A button pressed while he talks waits until he is done.

## 0.0.5

- New: warnings only, a warning for hot oil, Last drive, Quiet until I park, and his words on the screen.
- The test buttons do nothing while the car moves.
- A drive ends in Park, also a short one, and its numbers can no longer be mixed with the next drive's.
- When the car sleeps, its last values no longer count as new ones.
- A sentence that did not reach the speakers is tried again after a minute.
- The app and its background service each keep a log of their own, so that neither can damage the other's.
- Seven lines reworded: none praises high revs, eggs you on or talks about the road ahead.

## 0.0.4

- Warnings wait for the line being said instead of getting lost, and work without a speed.
- Time in Park is no longer time at the wheel, and nothing from before the car slept counts.
- The greeting goes by the car's own clock.

## 0.0.3

- 83 lines for 26 kinds of moments.

## 0.0.2

- The rally co-driver.
