# MootStone

A desktop app for x0x, written in Blood. If you came to make a small app that opens inside MootStone, read [`docs/apps.md`](docs/apps.md) instead.

## Blood

- Read its skill first: `share/skill/SKILL.md` in the toolchain (`~/.blood/toolchains/v0.0.28/`), or in <https://github.com/anomalyco/blood>. Then `blood guide`, `blood guide std` and `blood guide traps`.
- The version is pinned in `workspace.blood`, `scripts/build.sh`, `apps/mootstone/workshop.blood` (`TOOLCHAIN`) and the workflows.

## Where things are

- `apps/mootstone` is the app. `shore.blood` holds its state and what each message does, `pages.blood` what each page says, `shore_view.blood` how it is drawn, `desk.blood` the work done outside of the window, and `main.blood` the window.
- `packages` holds the parts that know nothing of the window. `packages/x0x_base` stays free of FFI.
- `docs/architecture.md` gives the reasons.

## Working

- After an edit: `blood check && blood test`. For what can be seen, also `scripts/build.sh`, then `./build/mootstone --demo --picture out.png`, and look at the picture in light and dark, wide and narrow.
- Start your own copy with `--demo`. It shows an invented home, and reads nothing of the owner's.
- Tests never open a microphone, a camera or a screen, never play a sound, and never ask the network.
- Pictures that are committed come from `--demo`. Never put a real name, address or id into code, a test, a commit or a picture.

## Rules that stay

- Nothing leaves the computer, and nothing is shared, installed or deleted, before the owner has said yes on a card that says exactly what will happen.
- What comes from the network, from an agent or from another program is untrusted: clean it (`x0x_base.text.clean`) before it is drawn, and never let it answer a question that is meant for the owner.
- Code that comes from elsewhere runs apart, in the sandbox (`packages/ext_host`).
- No clutter: no help screens, no settings that the app can find out for itself. Plain words, sentence case.
- Never read or print keys, tokens or the environment.
- Do not push, publish or install a changed MootStone unless the owner asked for exactly that.
