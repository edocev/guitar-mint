# Design: painted metal

Reference: `mockup.html` (fake data, no sound). Guitar gear lends material, type, colour and density. Controls stay standard.

## Look
- **One light, from above.** Painted metal, brushed panels and solid knobs share it. In the app, textures are drawn once and reused.
- **Paint means something.** Dirt `#bf411d`, movement `#e3b23c`, space `#235d71`, utility `#dcded8`. The paint never changes: only the lamp shows on or off.
- **Type:** Sofia Sans throughout. Extra Condensed 800 for names, Condensed for control labels, normal width for sentences.
- **Footswitches** are round sprung metal buttons in a hex nut, each with its own lamp. They act on the way down, stay down while held and spring back.
- **Amps:** each type has its own cabinet, faceplate, knobs and valve window: British green and brass, American sand and ivory, Modern black steel and aluminium, Bass blue and zinc behind punched steel. A loaded capture gets plain brushed metal. The amp's name is also its menu. Presets bring their own amp.
- **Glass** goes where gear has it: meters, valve window, lamp lenses, displays, the mic banner. Menus are smoked glass because they float over the pedals.
- **Never:** glass on pedals or panels, neon, glow without a light source, pill buttons, fake screws, wood or scratches, or another brand's look.

## Effects must do a job
- Needles, valves and the mic banner follow the signal. Lamps show what a pedal is doing, at most 3 flashes a second.
- Knobs turn to a new preset. Pedals lift when dragged.
- All of it stops when the system asks for reduced motion.

## Words
- Do not say what the screen already shows. No instructions a player knows. No "all is well" messages.
- A problem states the cause and, if it is not obvious, the fix.
- A 0 to 10 control shows its number only while touched. Real units (ms, Hz, dB) always show.
- Every control keeps a spoken name and state for screen readers, even where the text is gone.

## Behaviour
- Every change to the sound can be undone. Save appears only when there is something to save.
- Keys: 1 to 9 switch pedals, T tuner, M mute, Ctrl+Z undo.
- Pedals sit before or after the amp. Mic effects that are off fold their faders away.
- Tuner and settings replace the screen. No pop-up windows.
- Text contrast is at least 4.5:1.
