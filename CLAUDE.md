# Working in frost-plugins

Audio Unit plugins and guitar pedals for FL Studio on Apple-silicon Macs. Public, GPL-3.0.
Two people push here: teasleyw (Frost) and paigekenswil. Each plugin is its own folder
with its own README and build steps.

## Push your work as you go

- After every change that builds and works, commit and push to `main` straight away,
  so the other person can pull it and try it. Small commits, plain subject lines that
  say what changed ("Fuzz pedal: add a tone knob").
- Before you start, `git pull --rebase`. If a push is rejected, pull with rebase and
  push again; never force-push.
- A new pedal or plugin goes in its own folder (or under `PedalCircuits/` if it is a
  pedal modelled from a circuit), with a README that says what it is and how to build it.
  Add a row for it to the table in `README.md`.

## Never commit

- Audio (wav, mp3, flac, m4a, aif), renders, stems or recordings of anyone's songs.
- Build products: `build*/`, `.component` bundles, compiled test programs, `.o`, `.dSYM`.
- Other people's sample packs or MIDI packs (FL Studio's included).
- Keys, tokens, passwords or anything private. This repo is public.

The `.gitignore` covers most of this; check `git status` before each commit anyway.
