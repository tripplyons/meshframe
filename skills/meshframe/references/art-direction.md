# Art direction

Left to habit, you will make the video every model makes. This page is about making another one.

## Before the script

Write these down, briefly, for yourself:

1. **The subject's own world.** List ten concrete things from it: objects, materials, places,
   gestures, sounds, notation. A tide app has gauges, rope marks, moons, wet sand, harbor signs.
2. **One idea that organizes everything.** It should decide what is on screen, how it moves, and how
   it cuts. "The water line is the timeline" is an idea. "Clean and energetic" is not. If the idea
   would fit another product after swapping the name, look again.
3. **Four to six named colors**, as hex values, and what each is for. Two or three can fill the whole
   frame.
4. **One typeface with a reason**, two at most, and three sizes far apart, such as 300, 90, and 44.
5. **Scenes on a beat grid**, one line each: what is seen, what changes, how it leaves.

Then ask what you would have made without thinking, and compare. Wherever the plan matches that,
change it.

## What gives it away

Each of these is common in generated video. One alone may be right for a subject. Two or three
together are the look to avoid.

- Near-black with one neon accent. Purple, blue, or cyan gradients. Gradient text. Glow on
  everything. Glass panels.
- Particles, grids to the horizon, light rays, and orbs behind centered text.
- Everything centered, everything the same size, everything fading up.
- Three equal cards with an icon each. Rounded boxes inside rounded boxes. Pills as labels.
- Small spaced capitals above every headline. One word of the headline in another color or in
  italics. Small labels in a code font. 01 / 02 / 03 where nothing is counted.
- Cream paper, a high-contrast serif, and terracotta.
- A typewriter effect on text that nobody would type. A fake dashboard with invented figures.
- "Not just X. Y." "Meet the future of." Slogans that would suit any product.

## What works

- **Flat color, full frame.** `color =` on a scene fills it and picks readable text. A cut from one
  field to another is the cheapest strong transition there is.
- **Scale.** Crop a letter or a shape so that it leaves the frame on purpose, by a lot.
- **A left edge.** Hang text from one x for the whole video (`align = 'left', x = -860`) instead of
  centering each line.
- **Tight, large type.** At 200 px and more, tracking near -4% of the size.
- **Few words.** A headline of 1 to 5 words, at most 7 more elsewhere. Hold it for at least 0.25 s
  a word plus half a second.
- **Print texture.** Shade a flat shape from its color to a darker one of the same hue with grain,
  dots, or lines (`g:shade`). It gives depth without gloss. Keep to one angle for the light. Keep
  grain fine and faint; coarse or hard-edged noise looks like a broken picture.
- **Cut paper.** A soft shadow of 0.2 to 0.35 under shapes and large letters, all falling the same
  way, turns flat shapes into layers. Set it once with `mf.texture('grain', {shadow = 0.3})`.
- **Real things.** An actual command, the actual interface, the actual output. If two panels are on
  screen, one should cause what happens in the other.
- **A motif that returns changed.** Start with it, scale it up, multiply it, end on it.
- **Match cuts.** Something ends a scene at the place, size, and color that begins the next.
- **Empty space** that is clearly meant, next to something large.

## Motion

- Fast in, long settle: `ease-out-expo`, 0.3 to 0.7 s. Use `ease-in-out-expo` for a camera or an object
  that travels. Avoid `linear`, except for steady turning.
- Move things for a reason: a note plays, a value changes, attention should go there.
- Decide what stays still. If everything moves, nothing is noticed.
- Stagger by a few hundredths of a second in lists, or by exact fractions of a beat.
- Constant floating, pulsing, and drifting look like a screensaver. They are off unless you ask.

- Give each transition a reason: a kick opens as a ripple, a sweep turns like a clock hand, claps
  close like blinds, reeds turn to fluted glass. Three to five kinds in one video, and plain cuts between them.
- Export fast motion with `motionBlur=16`. It averages moments within each frame, as a camera does.

## Effects

They make a video rich when they belong to its idea, and cheap when they are laid over it.

- **Take them from one workshop.** Choose a material and stay with it. A print shop has plates out of
  register, overprinting, halftones, and solid shadows. Optics has lenses, fluted glass, and ripples. Paper has
  torn edges, stickers, and shadows. Mixing all three looks like a menu.
- **Strong, then gone.** Start an effect at a size that is clearly meant and let it settle to nothing, or
  to a trace, in 0.3 to 0.6 s. One that is weak and always on looks like a fault.
- **Build a chain in front of the viewer.** One effect a beat, each on top of the last, is a scene by itself.
- **Different per item, same per family.** Four letters in four treatments, all in the same inks, beat four letters in one.
- **Let the background take part.** Lines, dots, and a staff show a wave that a flat field hides.
- **Behind text, go quieter**: darker inks, and an `outline` in the field's color around the words to hold them apart.
- **Details to add when a scene feels empty**: an echo of its main shape cropped by the frame, a rule or a
  scale with real marks, the shapes of earlier scenes small at the edge, a texture that answers the beat.
- **Avoid** glow, chromatic fringes, and glitches as decoration, and coarse noise anywhere.

## Pacing

- Show something worth looking at within the first second.
- Shorten scenes as energy builds, then hold one after the drop. Put the biggest change in the
  picture on the first beat of the drop.
- A quiet bar before the peak makes the peak larger. So does silence.
- End on the name and what to do next, held for 2 to 4 seconds, with sound that ends rather than
  stops.

## Looking at the sheet

- Cover the words. Can you still tell what it is about?
- Shrink it. Is each scene different from its neighbors in color, scale, and layout?
- Which scene would you skip? Fix it or cut it.
- Which scenes are one shape on one color? Give each a second thing that reacts to the first.
- Look at 8 frames of each scene (`build video.lua scene=NAME frames=8`). Does each frame hold something
  that the last did not?
- Look at how things move (`mode=onion`) and how scenes change (`mode=cuts`), not only at how they rest.
- Would someone guess that a model made this? Say what gives it away, and change that.
