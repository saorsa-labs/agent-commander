# Making a small app for MootStone

This is for whoever writes the app, which is usually a coding agent. A small app is a program of its own that fills one page of MootStone with texts, buttons, boards and fields to write in. MootStone starts it in a sandbox: it has no network, and can write only to one folder of its own.

## Before you write

Blood is young, and it is not Rust, Go or Zig, though it looks a little like them. Read how it is written first:

- its skill: `share/skill/SKILL.md` in the toolchain (`~/.blood/toolchains/v0.0.26/`), or in <https://github.com/anomalyco/blood>
- `blood guide`, `blood guide std`, `blood guide traps`
- the six examples, each a whole app of one file with its tests. Begin with the one that is most like what was asked for:
  - [`examples/noughts`](../examples/noughts/noughts.blood): a game on a board, against the computer
  - [`examples/shopping`](../examples/shopping/shopping.blood): a list to add to and tick off
  - [`examples/notes`](../examples/notes/notes.blood): a list, and a large box to write in
  - [`examples/timer`](../examples/timer/timer.blood): a page with a clock
  - [`examples/watch`](../examples/watch/watch.blood): an app that keeps watch, and tells the owner something
  - [`examples/tally`](../examples/tally/tally.blood): only texts and buttons

Blood needs clang, which on a Mac comes with Apple's command line tools. If either is missing, tell the owner what is needed and why, and ask before you install it.

## The app

Two files in an empty folder. `package.blood`:

```blood
Package {
    name: "my_app"
    version: "0.1.0"
    entry: "my_app.main"
    caps: [.Fs, .Stdio]
    deps: [
        Dep { name: "small_app", source: .Git { url: "https://github.com/saorsa-labs/mootstone.git", branch: "main", path: "packages/small_app" }, caps: [.Fs, .Stdio] }
        Dep { name: "ext_wire", source: .Git { url: "https://github.com/saorsa-labs/mootstone.git", branch: "main", path: "packages/ext_wire" }, caps: [] }
    ]
}
```

`my_app.blood` has the state, which is all that the app remembers, and what happens to it:

```blood
namespace my_app

@derive(std.Json, Eq, Show)
pub struct State { pub pressed: u64 }

impl small_app.App for State {
    fn start() -> State { State { pressed: 0 } }
    fn press(mut s: State, id: str) { if id == "more" { s.pressed += 1 } }
    fn view(s: State) -> small_app.Page {
        let page = small_app.Page.new("Counter")
        page.text("Pressed ${s.pressed} times.")
        page.button("more", "Once more")
        page
    }
}

pub fn main() -> u8 needs { std.sys.Fs, std.sys.Stdio } { small_app.run<State>() }

test "counts" {
    let s = State.start()
    State.press(mut s, "more")
    assert s.pressed == 1 && State.view(s).wrong().is_none()
}
```

Then, in that folder:

```sh
blood pkg lock
blood test
blood build --release -o bin/panel
```

MootStone opens `bin/panel`. It has to be that one file, ready to run.

## What a page can hold

`view` builds the page from the state, from top to bottom, every time that something has happened.

| Call | What it is | What happens to the state |
|---|---|---|
| `page.text(words)` | a sentence. `page.big` is for what matters most, such as a score, and `page.quiet` for what matters least | |
| `page.button(id, label)` | a button. Those that follow each other stand side by side, and one or two after a field stand next to it | `press(id)` |
| `page.tick(id, label, on, away)` | one line of a list with a tick, for things to do or to buy. `away` can be left out; with it there is a small cross at the end | `press(id)`, or `press(away)` for the cross |
| `page.board(id, across)`, then `page.square(label, look, still)` for each | equal squares, so many in a row, for games, calendars and pixel pictures. The look is `.Plain`, `.Quiet` (empty), `.Accent` (teal), `.Warm` (rose), `.Blue`, `.Green`, `.Gold`, `.Purple` or `.Dark`, and MootStone chooses the shade. A still one cannot be pressed | `square(id, index)`, counted from 0 |
| `page.field(id, value, hint)` | one line to type in | `typed(id, text)`, and `enter(id)` for the Enter key |
| `page.paper(id, value, hint)` | a box with many lines, for notes and other longer text | `typed(id, text)` |
| `page.every(ms)` | asks for a beat, from 200 to 60000 milliseconds. Only while something moves, and only while the page is seen | `beat(ms)`, with the time that has really gone by |

- Keep what `typed` hands you in the state, and show it in the same field again. To empty a field after Enter or a button, put `""` in the state.
- What was typed always arrives before the button that was pressed after it.
- Ids are one word of letters, digits and `.` `_` `:` `-`, and no two on a page are the same.
- At most: 256 parts, 24 squares in a row and 400 on a page, 16 fields with 32 KiB each, 4,096 bytes in a text and 128 in a label.
- `Page.wrong()` says why MootStone would not show a page. Test it for every state that you can think of.
- An answer has to come within two seconds. The state is kept after everything that the owner does, in `state.json`, which nothing else should write.
- When you change an app that is in use, give each new field of the state a default (`pub notes: Vec<str> = []`). Without one, what was kept can no longer be read, and the app starts empty.

## An app that keeps watch

"Tell me when my laptop is back" is such a wish. An app can do two things besides its page, and says so in a file `needs.json` next to `package.blood`:

```json
["machines", "line"]
```

| In the list | What it gives |
|---|---|
| `"machines"` | `fn machines(mut s: State, all: [ext_wire.page.Machine])` is called with the owner's own machines: soon after the start, and whenever one comes, goes or gets another name. Each has an `id`, a `name`, a `kind` (`laptop`, `desktop` or `box`, guessed from its name), and whether it is `here` and whether it is `this` one |
| `"line"` | `page.line(words)` in `view` is what stands on Fae's page for as long as it is so, up to 160 bytes. The app then goes on while MootStone is open, also when its page is closed |

- [`examples/watch`](../examples/watch/) is the whole of such an app, made for "tell me when my laptop is back". Take its shape and not its wish: what is watched for, and when the line stands, comes from what the owner asked. "Has one gone quiet" is another app.
- Say in the line what has happened, in a few words: `Laptop is back`. MootStone puts the name of the app before it and the time behind it, tells the owner when it is new, and takes a new one at most once a minute. Without a call to `page.line` the line is gone, so say nothing while there is nothing to say.
- The state is kept, and `machines` is called again at every start. Compare with what you remember, so that nothing is told twice and nothing is missed.
- `here` means that x0x has heard the machine in the last quarter of an hour, so one that slept for five minutes was never away. After a start of x0x, a sleep of this computer or a time without network, `machines` can be called up to a quarter of an hour late, because only then is it sure who is away. Until it is called, what you remember still stands.
- You are not told the owner's machines while you write the app. Choose by `kind` or by the name in the wish, and let the owner choose another one on the page. Keep the `id`, because a name can change.
- There is no beat while the page is closed. Such an app wakes only when a machine comes or goes.
- The title of the page is its name on Fae's page, and the first one that a program gives itself stays.
- For now one app keeps watch at a time, it may keep 1 MB, and it cannot be shared.
- Leave `needs.json` out when the wish does not need it.

## What there is not

There is no picture, no sound, no keys for a game, no network and no date or time of day. If the wish needs one of them, make the nearest thing that is still good, and say at the end what is different. Chance can come from what the owner does: count the beats or mix the squares that were pressed into a number in the state.

## Make it good

Finish it as you would like to find it. Before you are done, go through it once as the owner would, from the first page on:

- **A board** says what is what with its colours, and has a sign or a letter only where a colour is not enough.
- **A game** is one that can be played: somebody to play against, or a goal. It says whose turn it is, ends by itself, shows the winning squares, counts the score and offers another round.
- **A list** has a field with one button next to it, is added to with Enter too, and holds one `tick` for each thing.
- **A tool** starts with something sensible already chosen, and shows its answer at once.
- What cannot be done now is not offered. What cannot be undone is asked twice.
- The first page is never empty: a hint in a field says what to do.

## In another language

Any language will do that gives one program for this computer. It has to speak the pipe that [`packages/ext_wire`](../packages/ext_wire/) describes: `frame.blood` says how the pieces are cut, and `page.blood` what is in them.

## Write for people

Whoever uses the app may never have programmed. Use plain words, sentence case, and the fewest buttons that do the job. Never show an error of the program itself.
