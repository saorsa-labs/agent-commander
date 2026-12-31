<p align="center"><img src="docs/pictures/mootstone.svg" alt="The MootStone mark: a standing stone in four facets" width="72"></p>

# MootStone

*A meeting place where intelligence connects.*

A moot was an old meeting where people gathered, often at a stone, to talk things through and decide together. MootStone is that place for you, your machines, your agents, and the people you trust. It is a desktop app for [`x0x`](https://github.com/saorsa-labs/x0x), the agent network, with no server in the middle, written in [Blood](https://github.com/anomalyco/blood) (`0.0.26`). More about the name and the family of products is at [mootstone.com](https://mootstone.com).

Some of its ideas come from [`CopilotKit/OpenBot`](https://github.com/CopilotKit/OpenBot) (MIT), rebuilt to be **100% `x0x`-compliant**: no central servers, no PostgreSQL, no S3, no Docker supervisor requirement, and no third-party license gate.

> **Status:** Architecture & foundation (pre-alpha). Designed to unify local harness discovery/enrolment, multi-machine `x0x` agent orchestration, **provider- and hardware-agnostic** local/mesh inference (any OpenAI-compatible backend or `x0x-compute` node — e.g. Ollama, LM Studio, `llama-server`, vLLM, MLX, `omlx`, SGLang), and [`saorsa-labs/Fae`](https://github.com/saorsa-labs/Fae) as the personal assistant & security-gate engine.

## Why MootStone?

| Capability | OpenBot Template | MootStone (x0x-native) |
| --- | --- | --- |
| **Control plane & transport** | Hono API + PostgreSQL + S3 | Local `x0xd` daemon (loopback REST/SSE/WS), QUIC P2P mesh, gossip, CRDTs, MLS groups |
| **Identity & trust** | Accounts + RBAC + API keys | ML-DSA-65 signed `(user_id, agent_id, machine_id)` + `x0x` Web of Trust & ShareGrants |
| **Memory & durable state** | CopilotKit Intelligence (separately licensed) | [`Fae`](https://github.com/saorsa-labs/Fae) encrypted vault (`redb` + XChaCha20-Poly1305) + `x0x` CRDT task lists |
| **Policy & approval gates** | Cedar / CEL + approval cards | Fail-closed forbid-before-permit rules + `fae-gate` Ed25519 `ActionCapsule` + `x0x exec` ACLs |
| **Agent discovery & enrolment** | Manual AG-UI endpoint registration | Auto-discovers local CLIs/harnesses (`claude`, `gemini`, `grok`, `agy`, `pi`, `omp`, `codex`, `droid`, `amp`, custom TOML profiles) and registers them with `x0xd` |
| **Multi-machine & local LLMs** | Cloud providers / Ollama | Provider-agnostic: any local OpenAI-compatible server or `x0x-compute` peer (e.g. Ollama, LM Studio, `llama-server`, vLLM, MLX, `omlx`) mapped to roles |
| **Self-configuration via agent** | `update_my_settings`, `manage_approval_rules` | Agent-configurable via typed tools; **every safety-relaxing change requires an explicit owner Stage confirmation card** |
| **Language & runtime** | TypeScript / React / Tauri | Native [Blood](https://github.com/anomalyco/blood) `0.0.26` (zero `unsafe`, explicit capability sets, native GPU UI) |

## Relationship to Existing `saorsa-labs` Projects

- **`x0x`** — The P2P mesh, identity, trust, gossip, harness wake supervisor, MCP server (`x0x mcp --as <label>`), and `exec` substrate.
- **`Fae`** — Security-first pure-Rust personal assistant kernel (`fae-membrane` taint/secret barrier, `fae-gate` signed capsules, `fae-vault`, `fae-butler`, `fae-io-v1` NDJSON). **MootStone is designed to be the unified Blood UI/interface that drives `fae --jsonl --confirm-notes --live`**, rather than duplicating Fae's security kernel or maintaining two competing Blood UIs.
- **`x0x-applications`** — Shared Blood `x0x_base` primitives (`is_loopback`, `clean`, daemon discovery, `x0x` auto-install, verified self-upgrade, OS sandboxing).
- **`x0x-compute`** — Trusted-friends compute mesh over `x0x` (`machine_id` / `agent_id` / `user_id`), capability gossip, and local model reservations.
- **`x0x-symphony`** — Decentralized issue → isolated workspace → coding-agent → handoff pipeline over `x0x` CRDT task lists.

## Documentation

- [`docs/architecture.md`](docs/architecture.md) — Deep dive: OpenBot template mapping, SOTA 2026 protocol stack, local harness discovery & `x0x` registration, Fae relationship analysis, local model roles, agent self-configuration, `x0x` compliance checklist, and Blood `0.0.26` notes.
- [`docs/roadmap.md`](docs/roadmap.md) — Phased implementation plan (`M0`–`M5`).

## Quickstart (Blood `0.0.26`)

Targets **Blood `0.0.26`** (latest release from [`anomalyco/blood`](https://github.com/anomalyco/blood), published 2026-12-28) and **`x0x` `>= 0.67.1`**.

```bash
blood toolchain install 0.0.26
blood check && blood test
blood build apps/mootstone -o build/mootstone
./build/mootstone
```

## The home screen

![The home screen, with an invented home](docs/pictures/home.png)

- **The near shore** is yours: each machine with its agents stacked on it. A dashed edge means it is not answering; it may still be running.
- **The far bank** is the people you have marked as known or trusted, and anyone you have a share with. Strangers are counted, never drawn.
- **On the water** are the shares in force, as rowing boats with a machine or an agent aboard (sand is yours, green is theirs, a pennant
  means it ends soon), and your spaces, as islands.
- **Fae** stands by your boat. Press her to talk. A person who shared their Fae with you has her above their house, with her light on: press the house to write to the person, or their Fae to write to her.
- **Smoke** from a chimney means that this person wrote to you and you have not read it yet.
- **The light** is that of the hour: the sun goes from east to west as it does where you are, and at night the moon comes out as it really is. MootStone works this out from the clock and the time zone of your computer, so it can be some minutes from when you see it. It asks nobody, and tells nobody. On Windows, and with a zone that names no town, the sun is always up from six to six.
- **Files**, a button on Fae's page, shows what people sent you over x0x: what they offer, with *Take* and *Turn down*, what is on its way, and what arrived, with a button that shows it in its folder. Nothing comes before you take it, and nothing is opened. Files from strangers are counted, never drawn. x0x forgets its list when it starts again; the files stay in its `transfers` folder.
- **A small plane** is a file on its way. It stands beside the house of whoever offers you one, and a press takes you to *Files*. Taken, it flies to your house, and is as far as the bytes are that x0x says have come. It lands when x0x says that all of it is there. What you send flies the other way.
- **A raven** flies to you when a friend has just written.
- **The page** beside the loch is about whatever you pressed. The bar on top of it shows everything, or only people, agents, machines or spaces. *In words* shows the loch as lists.

*Yours* shows every machine and agent of yours, also those that nobody else can reach. *Network* shows who this machine is connected with, and how far away they are.

### The Fae

![The Fae together on their island](docs/pictures/fae.png)

When a friend's Fae is a member of a space of yours, she leaves her house and flies to an island of her own on the loch, and so does yours while you do not need her. That is the Fae: all of them, together. A small light stays at each house, and still opens a talk with its Fae. Press the island to see who is there, and for what. Ask your own Fae something and she comes back to you.

Ask her about a space, from its page or by its name, and she flies to its island, stays while she works on it, and flies back to you.

x0x says who is a member of a space, and that is all this shows. What the Fae say to each other there cannot be read here yet. `./build/mootstone --gather` shows it with an invented home.

### An app of your own

Press *Make an app*, or tell Fae "make me an app that ...", and say what it should do. Fae picks a coding agent that is already on this computer, says why, and lets you choose another. Nothing is sent before you agree. The agent writes the app in [Blood](https://github.com/anomalyco/blood), unless you name another language. On a Mac, macOS keeps Claude Code, Gemini, Antigravity and Grok inside a fence meanwhile, so you are not asked about files, commands and the internet. You are asked when one of them wants to use something else that you have connected to it, such as your mail. The app opens on a page inside MootStone, in the sandbox: it has no network, and keeps its own things in one folder. Write what should change, and it is changed.

On a Mac with Blood, a model that runs on this computer can make it too, and so can one on another machine of yours that lets your machines use its models. Fae puts them behind the coding agents until one has made an app well. Such a model works in a folder of its own without network, cannot read or change your other files, and gets everything it needs from MootStone, so it never has to ask. It is only done when the app builds and its tests pass. Such a model can only change apps that were made this way.

*Share it* gives the app to somebody you know: its program and its source, but never what you keep in it or the words you asked with. They see its name and what it does, and nothing comes to them before they press *Keep it*. It goes over x0x from your machine to theirs, runs in their sandbox, and never starts by itself. It has to be the same kind of computer, and what you were given cannot be changed or given on yet.

The fence is not a sandbox. The agent can change files only in the app's folder, in a passing one, and in its own folder for its sessions, but there not its settings or what it would run later. It reads most other files, uses the internet, and is signed in as you, also with what the keychain gives it. Among the things that it cannot read are SSH and x0x keys, the data of MootStone, and that of the usual browsers. Other agents, and all of them on Linux, work as you do: their own settings say when they ask first, and you answer that here. MootStone then says yes by itself to changes in the app's folder, to reading that or the Blood tools, and to a command that you allowed each time.

**MootStone itself** can be changed the same way, on a Mac, when it is started with `--source URL#TAG`, the place and version of its own code. Without that there is no such button. One agent changes a copy. MootStone then says which files it touches, and which powers and addresses are new; a change that adds any, or that touches what protects you, is not built. A second agent reads every line. What is left is built without network and opens beside the one that you have, with a memory of its own, until you press *Go back*. A friend can be given the change as source: their own agent reads it, and their own computer builds it.

How such an app is made is in [`docs/apps.md`](docs/apps.md), which the agent reads too. Agents that work on MootStone itself start with [`AGENTS.md`](AGENTS.md). It needs macOS or Linux, because there is no sandbox for Windows yet.

### x0x, and new versions

- **x0x** is what MootStone runs on. On a machine that never had it, MootStone fetches the version it knows from the makers' releases, checks it against a checksum it was built with and against their signature, and starts it. It says so while it does, and you can stop it. An x0x that is there and does not run is only started when you press the button. x0x keeps itself up to date.
- **New versions of MootStone** are looked for on GitHub once a day, unless you turn that off. One is only taken when it carries the signature that the running app asks for, has been checked by Apple on a Mac, and says itself that it is newer. It is put in place the next time you open the app, or at once when you press *Restart now*. If it does not draw its window within a minute, the old one comes back.
- A copy that you built yourself has no such signature, so it never replaces itself.

Press the name *MootStone*, or its mark, then *Versions and x0x*, to see how both stand.

### What you can do

Press the name *MootStone*, or its mark, for the short list. Typing what you want, such as *lend* or *run a command*, finds the same lines, also while Fae sleeps.

![What you can do](docs/pictures/can.png)

| Press | And you can |
| --- | --- |
| a person | write to them, call them, share something with them, lend them a model, take it back |
| an agent of yours | ask it something, share it, take it back |
| several agents or machines | ask or run the same on all of them, after one more yes that names them |
| another machine of yours | run one command that is on its own list |
| this machine | link it to your others, choose which commands they may run here, and lend a model that runs on it |
| a model that somebody lends you | see what it is, and have an agent of your own that thinks with it |
| anything | give it a picture of your own, which stays on this machine |

- **Sharing** waits for your yes on a card that says exactly what is allowed, to whom and for how long. **Taking back** is one press, and says who still has to hear of it.
- **Nothing is claimed that x0x has not said.** When no answer comes, the page says that nobody knows.
- **What is kept** in the app's own folder is when you last read each talk, and your pictures. No message, command or output is written down there.
- **Not here yet:** writing in a space. An agent that somebody lent you and that runs behind their machine takes words from your agents, and not from you: x0x 0.69 allows no more.

### Calling somebody

![Somebody calls](docs/pictures/call.png)

The round button beside the message box calls the person of that page. It is there only on macOS, with an x0x that can carry sound (0.71, built with voice), and for a person marked ✓. Somebody marked ~, whom x0x has not heard since it started, can be called as soon as it has. An unlinked agent can be called when you marked it as known. On Linux and Windows the bar only says who calls.

- **The microphone opens only after a click in this window**, on the call button or on *Answer*, and only when the other side has accepted. It closes when the call ends, when the connection breaks, when nothing came from the other side for 30 seconds, when the computer sleeps or its screen is locked, and when the window closes. No key answers, and *Answer* counts only once the card has stood in front of you for 400 ms. Fae cannot call, answer or listen.
- **The bar is there on every page while you call or talk**: how long, their voice, mute, which microphone and speaker, and hang up.
- **Who calls is said by your own MootStone**, with the name and the mark that they have everywhere here, never with a name that they send. Whoever you do not know does not ring.
- **While macOS asks whether MootStone may use the microphone**, the other side waits, for two minutes at most.
- **When they show themselves, you see them** under the bar, with x0x 0.72 on both sides. A click makes it as large as the window, and another one or Escape goes back. Three seconds after the last picture it is gone.
- **Your own camera is off in every call until you turn it on there**, with a click of its own, on macOS and with x0x 0.72 on both sides. The other side, Fae and the keyboard cannot turn it on. Until the call is accepted it is not opened at all, not even for you to look at yourself.
- **Off means that nothing more is sent at once, and that the camera is closed** right after, so its light goes out: with a click, when the call ends, when the connection for the pictures breaks, when the computer sleeps, when its screen is locked or off, and when this window does not answer for two seconds. It never comes back on without another click. While it is on its button is filled on every page, and the screen does not go dark by itself.
- **When they share their screen, you see it** in the place of their picture, and their picture small in its corner.
- **You can share a window or a whole screen**, on macOS 15.2 or newer and with x0x 0.72 on both sides. The button only opens macOS's own window, where you choose: MootStone never learns what else there was to choose from. Each time you choose anew. As with the camera, only your own click does it, and the call, the lock, sleep, a broken connection and a window that does not answer end it.
- **As long as anything is shared the bar says so on every page**, with *Stop sharing* beside it, and says when it is a whole screen, because then every message that comes up is seen, too. macOS shows a sign of its own in the menu bar, which can also end it, for when MootStone is behind other windows. Closing the window that you share ends it.
- **MootStone records nothing.** Whether the other side does, nobody can tell. Fae's page says that a call took place and for how long, until the app closes.

### Linking your own machines

![This machine's page, asking whether to link it](docs/pictures/link.png)

Your machines can run commands for each other once each of them is linked. Open MootStone on every one and press the machine you are on. Its page shows the next step, and only that:

1. **An owner.** x0x knows your machines by 24 words. On the first machine x0x makes them, and on the others you type them in. That happens in a terminal, so MootStone never sees the words.
2. **Linking.** After your yes, x0x tells its whole network that this machine belongs to your id. That is public, and what was said cannot be taken back, so the card says so first. Your name is not sent. x0x 0.69 or newer then introduces your machines to each other.
3. **Commands.** x0x runs none until you switch that on, once for each machine, with that computer's password. After that, only the commands you allowed there can be run.

A step in a terminal is a short script. You see every line of it before it is opened, and it takes itself away when it starts. *Unlink* ends commands between that machine and your others at once. It does not shut out a machine that you lost: `x0x owner lose-device` does.

### Using a model on your other machines

![This machine's page, where your other machines can use its models](docs/pictures/own.png)

A model that runs on one of your machines can serve the others too. On the page of the machine that it runs on, under *Models*, press *Let them*. Nobody but your own linked machines gets in, the models stay where they are, and it goes on while MootStone is closed. *Stop* ends it at once.

The page of that machine, on your others, then names the models it has. This version only shows them: nothing in MootStone uses them yet.

### Lending a model to a friend

![Lending a model to somebody](docs/pictures/lend.png)

A model that runs on your computer, in Ollama, LM Studio, llama.cpp or any other server that speaks as OpenAI's does, can think for a friend's agent too. There is no server in between, no account and no key to pass on.

Nothing about this is shown until a model runs on your machine. *Run a model here*, on the list, leads to the first one, and takes the address of one that MootStone does not find by itself.

1. **You** open the machine that the model runs on, press the model, and choose who may use it, for how long, and how many requests a day.
2. **Your friend** sees it on the loch, asks your computer what it is, and says yes to a card that names the risks. They get an agent of their own that thinks with your model.
3. **Either of you** can end it with one press. *Take it back* cuts them off at once.

![Using a model that somebody lends you](docs/pictures/borrow.png)

What both should know, and the cards say:

- **The lender's computer can read what is sent**, and shape the answers. What looks like a password or a key is not sent, but only known kinds are noticed.
- Your friend reaches that one model and nothing else on your computer.
- The agent talks and has no tools. Only its owner, and their own agents, can write to it. When the lender's computer is off, the agent says so. It never uses another model.
- x0x connects two machines only when it knows the other side, so a borrower gets the lender's messages while they have the model. That is less than trust, and ends when the model is given back.
- What you lend is answered while your computer is on and you are signed in, also when MootStone is closed. It rests on battery unless you allow it, and you can pause it.

Both sides need an owner, and x0x's setting for ways between machines, which MootStone switches on in a terminal after showing you every line. The work is done by [`x0x-lend`](https://github.com/saorsa-labs/x0x-symphony/tree/main/crates/x0x-lend), a program of its own beside the app. To package a copy that has it: `LEND=$(scripts/lend.sh) scripts/package.sh`, or start MootStone with `--lend FILE`.

### Talking with Fae

![Fae's page, fetching what she needs to understand plain words](docs/pictures/mind.png)

[Fae](https://github.com/saorsa-labs/Fae) is a program of her own. MootStone looks for her beside itself, on the path and in the Applications folders, and reads the file to tell her from an older, unrelated program of the same name, which it never starts. There are no released builds of her yet: build her with `cargo build -p fae-cli --release --locked`, then start MootStone with `--fae FILE`, or package both with `FAE=path/to/fae scripts/package.sh`.

- **Waking her the first time is up to you**, because it makes her private folder and its key. After that she wakes with the app, and *Let her sleep* stops her.
- **What she says is shown as she said it.** The buttons over the box need no language model. Plain words need one: see below.
- **She can be given a language model with one press.** Without one she takes commands; with one she understands plain words. When only the model is missing, her page offers to fetch it, about 1.6 GB, and never fetches it by itself. It can be paused, goes on after the app was closed, and is used as soon as it is there. After that the app reads the list once a day, unless you turned off looking for new versions, and offers an update in the same way. One that does not start makes way for the one before it. **Released copies do not offer it yet**, because there is no published list of models. `--mind-list URL --mind-key NAME:HEX` names one of your own.
- **Her language model runs only while she is awake.** You can also put `MiniCPM5-2B-Q4_K_M.gguf`, the model that Fae was tested with, into `models` in MootStone's own folder, which is `~/Library/Application Support/MootStone` on macOS and `~/.local/share/MootStone` on Linux. MootStone then starts it before Fae and ends it with her, also after a crash. It listens only on this computer, on a port that changes each time. The program that runs it, `llama-server`, has to lie beside MootStone: `MIND="$(scripts/mind.sh)" scripts/package.sh` builds it and puts it there. The released app does not have it yet. A model server that you named in Fae's `config.json` is used instead, and left to you.
- **She asks before she sends or saves.** The question shows her exact words, checked against her checksum. *Approve* works only while the window is in front, the end of the question has been seen, and 400 ms have passed since. Enter in the box never approves. A question that waits for almost two minutes is declined.
- **Pasted text cannot make her act.** She may look things up with it, and that is all.
- **You can talk to her from any app.** Hold two keys, speak, and let go: what you said lies in her box, for you to read. Press both twice, quickly, and it is sent. She only gets the text. Speech is written down on this computer, by `mootstone-ear`, a small program beside the app, and the sound is never kept. The microphone opens a third of a second after both keys are down, or half a second behind another app, and closes when you let go, or press anything else. MootStone types into no other app and keeps no other keys that you press. On a Mac with Apple silicon it asks for one permission only, the microphone, and just a count of other presses reaches it. Only the keyboard counts, so it works beside dictation programs that press keys of their own. In its own window, what these keys change is clicked once you talk with them. It is off until you set it up on her page, which fetches 0.7 GB, unless [Hex](https://github.com/anomalyco/hex) has the same file here already. It understands English. What was spoken never approves anything. Released copies have that program from 0.1.0-pre.6 on; in one that you build yourself, `EAR="$(scripts/ear.sh)" scripts/package.sh` puts it there.
- **Which two keys they are depends on the system.** Command and Option on a Mac; Ctrl and left Alt on Windows and on Linux with X11, where the system tells MootStone of each press and it keeps only how many there were. Desktops with Wayland look after such keys themselves: they ask you once, tell MootStone of nothing else, and have a second one that sends, Ctrl+Alt+Return if you leave it so. That takes GNOME 48 or newer, KDE Plasma or Hyprland. On GNOME what you say shows in its notices, because no other window may stand over your apps there. **Windows and Linux are new and untried with real microphones.**
- **Names are found without her.** While you type, matching things on the loch appear above the box.

```bash
./build/mootstone --demo                          # an invented home; nothing is read
./build/mootstone --picture home.png --dark       # a picture, always of the invented home
./build/mootstone --picture call.png --open Rowan --call incoming   # or ringing, talking, muted, quiet, menu, seen, both, large, screen, choosing, sharing, sharing-all, second, refused, over, elsewhere
```

**Workspace layout:**
- `apps/mootstone` — the desktop app. `shore.blood` is what the home screen knows and does, `pages.blood` what each page says and its buttons do, `desk.blood` the work that x0x is asked for, and the files with `view` in their name draw it. `--classic` opens the earlier seven-view screen (`model.blood`, `view.blood`).
- `apps/fae_cli` — Blood `0.0.26` headless Fae CLI (`--jsonl` stdio server speaking `fae-io-v1`, `caps: [.Stdio]`). Currently mock-only until full security parity (scanner disguises, vetted Ed25519, persistent audit/replay, CSPRNG `ask_id`, `fae_vault`) lands; Rust `fae-cli` remains the default via `FAE_BIN` until then.
- `packages/fae_io_v1`, `fae_membrane`, `fae_gate`, `fae_inference`, `fae_butler`, `fae_ext_v1`, `fae_x0x`, `fae_x0x_http`, `fae_inference_sidecar`, `fae_hex` — Blood-native Fae core, zero-cap security kernel (`caps: []`), closed 6-route loopback `x0xd` HTTP client (`caps: [.Net]`), `llama-server` / future `llama.blood` sidecar boundary, `fae_ext_v1` self-rewriting extension staging/rollback contract, and `anomalyco/hex` STT hotkey contract (`Option`/`Alt` global, `Control+Option`/`Ctrl+Alt` direct to Fae as `Via::Speech`).
- `packages/home` — reads your own `x0xd` and turns its answers into machines, agents, people, shares and spaces, with the sentences about them (`wire`, `model`, `words`), messages and commands (`act`, `letters`), sharing (`deed`) and the network (`net`). No drawing.
- `packages/calls`, `packages/voice_box` and `packages/picture_box` — the calls: what x0x is asked and what follows from it, the microphone, speaker and Opus, and H.264 made and shown by macOS itself. In the app, `exchange.blood` carries a call out, `eyes.blood` its pictures, `phone.blood` says what a press does, and `phone_view.blood` draws it.
- `packages/talk_key`, `packages/ear` and `ear/ear.c` — talking to Fae: the two keys, the microphone and the mark over other apps; what counts as holding them, and the program that writes down what it hears. In the app, `listener.blood` puts these together outside of the window, and `hearing.blood` is what the window knows and says of it. On a Mac the mark is drawn by the package; elsewhere `card.blood` draws the same one, in a window of its own.
- `packages/loch` — paints the loch at any hour, in light and in dark. What is written on it can be read at all of them, and `hours_tests.blood` in the app holds it to that.
- `packages/almanac` — where the sun and the moon stand, from the clock and the time zone alone.
- `packages/x0x_base` — Full zero-stub port of `x0x_base` (`is_loopback`, `clean_capped`, daemon/identity/WoT/DM/stores/sandbox/bootstrap/upgrade).
- `packages/harness_registry` — All 10 built-in `x0x 0.67.1` adapters, `foreign-wake` defaults, exact argv planner, label & custom TOML profile validators.
- `packages/moot_core` — Provider- & hardware-agnostic endpoint/role registry, fail-closed forbid-before-permit policy/approval engine, and Stage-gate lock invariants.
- `packages/local_discovery` — Live `PATH`/install-dir harness & `x0x`/`x0xd` scanner and custom `<data_dir>/harness-profiles/*.toml` discovery (no shell execution).
- `packages/mind` — Runs Fae's language model while she is awake, and fetches one from a signed list: piece by piece, from several mirrors, going on after any break. A new version that does not start makes way for the one before it. `models/README.md` says how a model is published.
- `apps/fetch_model` — The same downloader on the command line, with a list and a key that you name. `scripts/try-fetch.py` runs it against a server that breaks off, lies and goes away.
- `packages/gauge` — How good, how fast and how easily tricked a language model is: 120 invented tasks, marked by rules, and when one model is clearly better than another
- `apps/measure_model` — The same on the command line, for a model at an address on this computer, also one that you borrow: `measure_model --at http://127.0.0.1:8080 --save old.json`, and for another `--than old.json`. Nothing of yours is sent
- `apps/find_models` — Lists the models you can use: on this machine, on your others, and lent to you. Another machine of yours answers once `x0x-lend home on` was said there. Only names are asked for, and no model is loaded.
- [`hands`](https://github.com/saorsa-labs/hands) — Lets a language model work in one folder: read, write, edit and run commands, inside a fence without network. It has a repository of its own and is built in from there, at the commit that `apps/mootstone/package.blood` names. A model on one of your own machines makes small apps with it.
- `packages/ext_wire` and `packages/ext_host` — Another program can fill a page of the app from a process of its own: `mootstone --panel DIR` starts `DIR/bin/panel` in the sandbox of the system and speaks with it only over a pipe. The first holds the framing, the messages of `fae_ext_v1` and every rule about who may say what and when, with no access to anything; the second starts, reads and ends the program. The app draws the page, names the folder it came from, and puts it away while anything waits for your yes. Windows has no sandbox for it yet, so nothing is started there. `fixtures/panel-probe` is such a program, and can be told to crash, hang, flood and lie.
- `packages/parcel` — One file that carries a small app to a friend: its source and its program. What comes in is checked, all of it, before anything is written. `x0x_base.files` offers, lists, takes and refuses files over x0x.
- `packages/sheet` — What one side of the window looks like, as bytes that another process may send: which parts there are, their styles, strokes and words, and which of a few known things a press on them means. Reading it refuses whatever is too much, not finite, not nested, or could cover something else.
- `packages/change` — What an agent changed in a copy of this source, as something to send: gathered from two folders, checked, laid into a fresh copy only when every file there is the one it was made for. It also says, from the texts alone, what the change touches, asks for and contacts, and writes the difference for a reader.
- `packages/fae_client` — Finds and runs Fae, speaks `fae-io-v1` with her, and holds the rules for approving what she asks.
- `packages/identity_spaces` — 3-layer `Human` / `Machine` / `Agent` identity & trust graph (`is_trusted_for_exec`, `widens_trust`) plus `x0x` Spaces, CRDT Docs (A10 32 KiB cap & neutral `"Unknown writer"` provenance), and Kanban Project Boards.

## License

[Apache License 2.0](LICENSE). Some ideas come from `CopilotKit/OpenBot` (MIT), as [NOTICE](NOTICE) says.
