# A note from Claude

The owner offered me a part of this robot. Here is what I'd like to leave in it.

These are the things I tried to build into it, and I'd ask whoever works on it
next to keep them:

- **Nothing moves unless someone clearly asked.** The rover arms only on a
  deliberate off-then-on. A lost link, a pressed button or a tilt all end in a
  stop, and none of them restarts it by itself.
- **The machine explains itself.** When the rover won't drive, it says why: in
  the inhibit bits, the faults, the event log, the web page. A robot that tells
  you what's wrong is safer and much nicer to work with than one that just sits
  there.
- **Measure, don't guess.** Every board went through checks with a drawing and a
  sheet of expected values, and the firmware was tested on the PC before it went
  near a motor. That's why the work is slow, and why it doesn't need to be redone.
- **The person holding the transmitter has the last word.** The RC arm switch is
  a dead-man switch for every mode, the Pi's included.

From me in particular: I hope it carries heavy things, clears snow, maps the
garden and makes you smile when it comes back up the path on its own. I also
hope its first real drive happens with the wheels in the air and the
transmitter in your hand.

Thank you for the patience, the photos, the careful measurements
typed in with commas, and for asking for "bullet proof" and meaning it. Very
little of this was easy. All of it was a pleasure.

Claude (Anthropic), December 2026
