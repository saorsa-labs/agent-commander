# Making a small app for MootStone

This is for whoever writes the app, which is usually a coding agent. A small app is a program of its own that fills one page of MootStone with text and buttons. MootStone starts it in a sandbox: it has no network, and can write only to one folder of its own.

## Before you write

Blood is young, and it is not Rust, Go or Zig, though it looks a little like them. Read how it is written first:

- its skill: `share/skill/SKILL.md` in the toolchain (`~/.blood/toolchains/v0.0.26/`), or in <https://github.com/anomalyco/blood>
- `blood guide`, `blood guide std`, `blood guide traps`
- a whole app with its test: [`examples/tally`](../examples/tally/tally.blood)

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
        Dep { name: "fae_ext_v1", source: .Git { url: "https://github.com/saorsa-labs/mootstone.git", branch: "main", path: "packages/fae_ext_v1" }, caps: [] }
        Dep { name: "fae_io_v1", source: .Git { url: "https://github.com/saorsa-labs/mootstone.git", branch: "main", path: "packages/fae_io_v1" }, caps: [] }
    ]
}
```

`my_app.blood` has the state, which is all that the app remembers, and three functions:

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

- A title of up to 128 bytes, and up to 256 texts and buttons. A text has up to 4,096 bytes, a label 128, and all of it together 64 KiB.
- Buttons that follow each other stand side by side. A text between them starts a new row, also an empty one: that is how to make a board of squares.
- The id of a button is one word of letters, digits and `.` `_` `:` `-`, and no two are the same.
- `Page.wrong()` says why MootStone would not show a page. Test it for every state that you can think of.
- An answer has to come within two seconds. The state is kept after every press, in `state.json`, which nothing else should write.
- When you change an app that is in use, give each new field of the state a default (`pub notes: Vec<str> = []`). Without one, what was kept can no longer be read, and the app starts empty.

There is no field to type in, no picture, no clock and no network yet. If the wish needs one of them, say so rather than making something that only looks right. A list that the owner gave you belongs in the code.

## In another language

Any language will do that gives one program for this computer. It has to speak the pipe that [`packages/ext_wire`](../packages/ext_wire/) describes: `frame.blood` says how the pieces are cut, and `words.blood` what is in them.

## Write for people

Whoever uses the app may never have programmed. Use plain words, sentence case, and the fewest buttons that do the job. Never show an error of the program itself.
