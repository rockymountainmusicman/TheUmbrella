# TheUmbrella by Umberfield Audio

Captures amps, pedals, cabinets, rooms and plugin chains, as NAMs (Neural Amp Modeler) and impulse responses.

* **Outboard or plugins:** out of your interface, through real gear and back in, or through a chain of VST3 plugins, NAMs,
  IRs and our own effects (The Workshop is built in).
* **Inside your DAW:** the VST3 (and Audio Unit on the Mac) uses the DAW's own channels. One copy makes a loop: its track's
  output goes to the amp's channel, or out of your audio card to real gear, and comes back into its track's input, with
  input monitoring on. Where a DAW refuses a loop, a second copy in front of the amp sends the signal.
* **48 kHz:** it warns you before a NAM capture at any other rate, and can switch your interface.
* **From any DAW:** save the signal as a file, play it through a rig in Pro Tools, Cubase, Logic or any other program, and
  bring the recordings back in (WAV, AIFF or FLAC).
* **Up to four mics at once,** lined up in time and polarity by themselves, with a nudge and a flip by hand.
* **X-ray:** every mic or capture in its own color, showing what they share and what each one adds. Up to eight layers.
* **Ring of eight:** the same mic at eight spots around an amp, all at once or one mic moved from spot to spot. Saved as a
  left and a right capture that belong together, or as one in mono. **Depth** puts back as much of the real distance
  between the mics as you like.
* **Trim overlap:** where lined-up mics say the same thing they pile up. It finds those frequencies and brings them down in
  the blend, with a switch to compare by ear.
* **Blend finished captures:** pick two to eight .nam files, or IRs, of the same gear (From a DAW, then Blend NAMs or IRs). They
  meet on the X-ray, lined up and equally loud, with a level for each, and it tells you when two are the same. IRs become one
  IR on the spot. NAMs become one new capture to train, which loads anywhere a .nam does. Blend your own, or ones whose
  license allows it.
* **Edit** a capture before you train it: a four-band EQ with low and high cuts, a compressor and a normalizer. The edit is
  a new capture, and the original stays as it is.
* **NAMs** are trained on your own computer with TheUmbrella Trainer, without the internet, or on Google's free computers with
  the notebook that is saved beside each capture. It times the training first and tells you how long each length takes. A
  capture's folder can be copied to a faster computer and opened there. **Cabinet and reverb IRs** need no training: 48 kHz,
  24-bit, mono.
* **Details:** the name, maker, make, model, kind of gear and tone that a .nam carries, for a capture of yours or a copy of any
  other .nam. The sound isn't touched.
* **Listen** with a test guitar in twelve pickup settings, or a dry recording of your own.

Captures, IRs and templates are saved in Documents, TheUmbrella. The first NAM capture needs NAM's test signal, a 27 MB
download. Capture only plugins whose license allows it.

## Installers

Every push builds them: open the newest run under **Actions** and take `TheUmbrella-Windows`, `TheUmbrella-Linux` or
`TheUmbrella-Mac`. They aren't signed yet, so Windows and macOS warn about an unknown maker.

TheUmbrella itself is under **Releases** too, together with **TheUmbrella Trainer**, a separate and larger download for Windows:

* `TheUmbrellaTrainer-Windows-NVIDIA-Setup.exe` with all its `.bin` files in the same folder, for a computer with an NVIDIA
  card (Maxwell, the GTX 900 series, or newer). It uses the processor where the card can't be used.
* `TheUmbrellaTrainer-Windows-Setup.exe` for any other computer.

## Build

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel 4
ctest --test-dir build -C Release --output-on-failure
```

The panel and the capture code are Modular DAW's own (`Source/app/Umbrella*.h` in the ModularDaw repository, pinned in
`CMakeLists.txt`), so both programs always have the same TheUmbrella. This repository holds the program around them:
`Source/Main.cpp`, the plugin around them (`Source/Plugin.cpp`), the icon and the installers.

Neural Amp Modeler is by Steven Atkinson. This is an independent program, not affiliated with it. The fonts, Limelight and
Zilla Slab, are under the SIL Open Font License.
