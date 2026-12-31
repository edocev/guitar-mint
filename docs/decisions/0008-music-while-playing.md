# 8. Other programs are heard together with the guitar

Date: 2026-12-31. Status: accepted. Changes part of 0003 and 0006.

**Decision.** In guitar mode an extra output called "Guitar Mint" appears. What other programs play on the card goes
there, and we mix it with the guitar. It has its own volume, "Music".

**Why.** We hold the card alone for the shortest delay. Programs that were sent to it froze, and the sound server
remembers a card per program, so they froze again by themselves. People also want to play along with a song.

**How.**
- The output is a `module-null-sink`, and we record what it plays. Nothing has to be installed.
- The two clocks differ, so the music is played up to 0.2% faster or slower to keep about 40 ms waiting.
- Music is added after the guitar's volume and mute, before the limiter. Mute silences only the guitar.
- Programs move before we claim the card, and go back after we release it.
- Whatever is sent to the card meanwhile moves to our output. Other speakers chosen by hand stay chosen.

**Limits.** The guitar's delay is unchanged, music arrives about 50-60 ms late. After a crash other programs play
unheard until the app starts again or another output is chosen.
