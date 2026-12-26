# Working with footage and speech

Look at media before you place it:

- `media.inspect MEDIA` reports the file's size, duration, and streams;
  scene `cuts` (source times where the picture changes; `threshold=0.15`,
  lower finds more); the audio's loudness, peaks, and silent ranges; and
  whether it has a transcript. `sheet=PATH` also writes a contact sheet of
  the file (`count=12`).
- `media.transcribe MEDIA` turns speech into text with word timings and
  stores it in the project, so later calls are instant (`force=true` redoes
  it). It needs `whisper-cli` (`brew install whisper-cpp`) and a model file:
  `model=PATH`, `$MESHFRAME_WHISPER_MODEL`, or a large-v3-turbo model or
  else `ggml-base.en.bin` in `~/.cache/meshframe/whisper`. If either is missing, the
  error says how to get it; ask the user before installing or downloading.
  Transcription can take a while for long files, so over the socket pass
  `--timeout 0` (or a long timeout) to the CLI.
- `media.transcribe MEDIA start=S end=E` transcribes only that source range
  and replaces the words in it, keeping the rest of the transcript.
  `prompt="..."` gives whisper text to continue from: a punctuated sentence
  that uses the names to spell keeps capitals, punctuation, and spellings.
- `transcript.get MEDIA [start] [end] [words=true]` shows the transcript
  between source times.
- `timeline.transcribe [tracks] [prompt]` mixes the audio tracks (default
  every unmuted one; `tracks=A1,Voice` to choose) from the first clip to
  the last, transcribes the mix, and stores the words in timeline seconds.
  Words whisper gives one shared start get their own, spread by letter count.
  `timeline.transcript` shows them, and the project script reads them as
  `transcript.words` (see scripting). Run it again after you change the
  voice edit.
- `media.speech MEDIA [start] [end]` lists the spoken ranges between pauses:
  quiet (20 ms windows under `threshold`, default -40 dBFS) of at least
  `min` seconds (default 0.5) is cut, keeping `pad` seconds (default 0.07)
  on each side. `place=TIME` also places the ranges back to back from that
  timeline time as linked media clips: jump cuts in one undo step.
- A media file that changes on disk (by size or modification time) is probed
  again when the project opens, and every second in a running session. Its
  decoded frames and audio are read again, and its transcript is dropped.
  `media.refresh` does this now; `force=true` probes every file.

To remove the noise behind speech (fans, hiss, a room), use `denoise`. It needs
no setup:

```sh
meshframe-cli effect.add 12 denoise          # clip 12, on an audio track
```

```lua
s:video('talk.mp4', {denoise = true})        -- plays the sound of the video, cleaned
mf.clip{media = 'voice.wav', start = 0, duration = 12, denoise = 0.8}   -- keeps a little of the room
```

It keeps the sound in sync and the voice as loud as it was. It removes anything
that is not speech, so keep music on another track. A strong hum also needs
a `highpass` at about 100 before it. `mix` (0 to 1) is the amount. `model=PATH.rnnn` or
`$MESHFRAME_RNNOISE_MODEL` names another RNNoise model; when that cannot be
read, the sound passes through and `check` and
`export` say why.

In a script, `duck = true` on the voice lowers the music of `mf.music` while it
speaks (`duck = 8` by 8 dB instead of 12).

Other audio cleanup uses effects too (`schema audioEffects`): `highpass`, `eq` (a
peaking band: `freq`, `gain`, `q`), `compressor`, and `limiter` (`ceiling`,
`release`). For the level, `track.loudness Voice -16 peak=-3`
measures that track alone and sets its static `gain` and peak `limit`
(`track.set` changes them; `limit=off` removes the limiter).

- `captions PATH [replace] [lineLength]` writes captions for the speech on
  the timeline: SRT, or WebVTT for a `.vtt` path. It uses the transcripts of
  media clips on unmuted audio tracks, at the times the clips play them, so
  transcribe the media first. Captions follow sentences and pauses, with up
  to two lines of `lineLength` characters (default 42). Pass names whisper
  mishears as `replace='{"VLLM": "vLLM"}'`, then read the file for others.
- `transcript.find TEXT [media]` finds spoken words, ignoring case and
  punctuation. Each match gives source `start` and `end` and, under
  `timeline`, every clip that plays it with its timeline times (`partial`
  when the clip trims part of it, `backward` when it runs backwards; a clip whose
  speed turns can play it several times). Use these to cut by what people say: find
  the first and last words of the part to keep, then `clip.split` and
  `clip.trim` at those times.
