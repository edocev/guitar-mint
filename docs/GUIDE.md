# Guide

## Guitar
- **Pedals:** press the footswitch or its number. Drag a pedal to move it, use `+` to add one. `...` moves or removes it.
- **Amp:** its name is a menu. The cabinet is chosen below it.
- **Your own sounds:** "Open a capture file" in the amp menu takes a `.nam` file, "Open a speaker recording" in the
  cabinet menu takes WAV, AIFF or FLAC. Only open files from people you trust.
- **Presets:** Save appears once something has changed. Undo works for every change.
- **Volume** is the guitar, **Music** is everything else. Mute and the tuner silence only the guitar.

### Bass amp
| Control | Does |
|---|---|
| Blend | Clean at 0, all drive at 10. The clean side keeps the lows solid |
| Voice | Tight at 0, raw at 10 |
| Comp | Evens out the clean side |
| Growl | More low end into the drive |
| Bite | More attack and clank |

![The tuner](images/tuner.png)

The **tuner** shows the nearest note with its octave. There is nothing to choose, so any tuning works.

### Playing along
In guitar mode the desktop shows an output named "Guitar Mint". What played on the interface moves there by itself and
is heard together with the guitar. It goes back when you change to Mic or quit.

## Mic
1. Change to **Mic**.
2. In your call, choose **Processed mic** as the microphone.
3. **Hear myself** plays you back. Use it only with headphones, or it howls.

Closing the window keeps the mic working. The icon in the panel brings the window back, and quits.

## Settings
- **Response:** Fastest has the shortest delay, Safest the fewest crackles.
- **Start with the computer** starts it hidden in the panel, in Mic mode.
- Settings and sounds are kept in `~/.config/guitar-mint`.

## When something does not work
| What happens | What to do |
|---|---|
| Crackles | Settings, Response: Balanced or Safest |
| "Another program is using" the interface | Close the program that has it, such as a recording program |
| No sound from the guitar | Check Mute, Volume, the input in Settings, and the gain on the interface |
| "Too loud" | Turn down the gain on the interface |
| A video stopped when you changed modes | Reload its page once |
| Other programs are silent after a crash | Start the app again, or choose another output in the desktop's sound menu |
| The delay is noticeable | Settings, Response: Fastest, and 48 kHz |
