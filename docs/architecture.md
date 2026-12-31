# MootStone: Architecture & Deep Research

> First called `x0x-bot`, then `agent-commander` (2026-12-25), and **MootStone** since 2026-12-27.
> Written in **Blood `0.0.28`**; fully **`x0x`-compliant**; template-inspired by **`CopilotKit/OpenBot`** (MIT).

---

## 1. OpenBot Template Analysis (`CopilotKit/OpenBot`)

OpenBot (16.8k★, MIT) is a production-grade open-source AI coworker workspace with several design ideas worth adopting verbatim — and several enterprise/centralized dependencies we must **explicitly replace** for `x0x` compliance.

### What we adopt as our design template
1. **Standing Roles & Bot Templates**: Every agent has a durable profile (name, title, role instructions, skills, allowed tools, default backend/harness, delegation order) — instantiated cleanly from reusable templates.
2. **Unified Approval Model**:
   - Modes: **Manual** (always ask on a card), **Auto** (safety check approves routine edits; holds back risky steps; stops after 3 consecutive or 20 total holds and reverts to Manual), **Skip approvals** (explicit, scoped to one conversation or one owned agent).
   - **Never skip in Auto**: deleting, sharing, paying, credentials/keys, and security/safety policy changes.
   - **Anti-accident rule from OpenBot**: when an agent *lowers* a safety setting for you (e.g., Manual → Auto, or widening an allowlist), it **must** show a before/after card and can **never** do so in a background routine.
3. **Policy-as-Code (Cedar-style, Fail-Closed)**:
   - Forbid (deny) rules evaluated before permit (allow) rules.
   - Missing/malformed policy permits nothing (fail closed).
   - `dry-run` mode logs decisions without blocking so operators can test rules safely.
4. **Clean Separation of Routines / Goals / Proactivity**:
   - **Routines**: scheduled work that *acts*.
   - **Goals**: outcomes driven by routines or wake events.
   - **Proactivity**: passive checks that *only tell you* (alerts), never act autonomously without escalation.
5. **Agent-Configurable Control Plane**:
   - Just like OpenBot's `update_my_settings`, `manage_approval_rules`, and template-creation cards, `mootstone` exposes typed tools so a lead agent can configure your workspace, register harnesses, wire local models, and draft policy updates.
6. **Three-band Attention UX**:
   - Surface what is *Running*, *Needs You / Warning*, *Scheduled*, *Idle/Off* without polling external backends.

### What we replace for strict `x0x` compliance
| OpenBot component | Why we reject it | `x0x`-compliant replacement |
| --- | --- | --- |
| Hono API server + PostgreSQL | Centralized database & single point of failure | Local `x0xd` daemon (loopback only) + `x0x` CRDT task lists + `fae-vault` |
| S3 object storage | Cloud / central artifact store | Local content-addressed store + optional **Autonomi** immutable pinning |
| Docker Compose + Kubernetes + k3d | Heavyweight infra; violates zero-server desktop goal | Native Blood binary + `x0xd` + OS sandboxes (`sandbox-exec` Seatbelt / `bwrap` / Win32 AppContainer) |
| CopilotKit Intelligence | Separately licensed external service | `Fae` local encrypted vault (`redb` + XChaCha20-Poly1305) + local DeepSeek/Qwen models |
| Cloud auth / org RBAC | Centralized identity provider | ML-DSA-65 signed `(user_id, agent_id, machine_id)` + `x0x` Web of Trust & ShareGrants |
| `COMPUTER_TOKEN` HTTP proxy | Shared secret for containers | `x0x exec` (`x0x-exec-v1\0` over gossip DM) with strict argv ACLs in `exec-acl.toml` |

---

## 2. SOTA 2026 Control-Plane Protocol Stack

Modern multi-agent control planes converge on **three complementary wire protocols** plus **policy-as-code** and **isolated execution**:

1. **MCP (Model Context Protocol)** — *Agent → Tool*:
   - Already implemented by `x0x mcp --as <label>` (stdio JSON-RPC 2.0, supports `2024-11-05`, `2025-11-25`, `2026-07-28`, scoped rider token, never reads owner `api-token`).
   - `mootstone` exposes **control-plane tools** over MCP (discovery, enrolment, routing, policy editing, status) so any CLI agent (Claude, Gemini, Grok, Codex, Antigravity, etc.) can inspect and configure it.
2. **A2A (Agent-to-Agent)** — *Peer → Peer discovery & delegation*:
   - Already served by `x0xd` at `/.well-known/agent-card.json` (token-gated `OwnerAuth::SessionOrDurable`).
   - Declares `x0x/1.0`, `x0x-direct/1.0`, `crdt-tasklist/1.0`, `foaf/1.0`, `mls/1.0`.
3. **AG-UI / NDJSON Event Stream** — *Agent → Human UI*:
   - Bidirectional streaming of progress, tool calls, state deltas, and human-in-the-loop approvals.
   - Mapped directly onto `x0xd`'s SSE (`/rider/events`, `/events`) and WebSocket (`/ws?token=<session_token>`), plus Fae's `fae-io-v1` NDJSON protocol (`Input`/`Output`, `shown_sha256`, `decide`).
4. **Policy-as-Code + Taint Barrier**:
   - Combines OpenBot's Cedar-style forbid-before-permit evaluation with `Fae`'s compile-time `Origin × Effect × Taint` matrix (`fae-gate`) and 14 ReDoS-safe secret-redaction rules (`fae-membrane`).
   - Untrusted peer messages are **never** allowed to trigger configuration changes, safety downgrades, or shell execution without explicit owner approval.
5. **Deterministic Graph Orchestration (not free-form roleplay loops)**:
   - SOTA 2026 local multi-agent consensus: unconstrained roleplay loops drift into circular tool calls on 14B–32B local models.
   - Use explicit, checkpointed state machines (`Plan → Execute → Critique/Verify → Approval Gate → Commit/Retry`) with hard step caps.

---

## 3. Local Discovery, Harness Registration & `x0x` Lifecycle

`mootstone` treats the local machine as a first-class managed inventory:

### Built-in harness discovery (aligned with `x0x/docs/harness-adapters.md`)
Scans `PATH` and known install locations, checks CLI `--version`, and classifies **adapter verification** and **cross-owner (`foreign-wake`) safety** automatically:

| Adapter | Binary | Verified version | Cross-owner mode (`foreign-wake`) | Notes |
| --- | --- | --- | --- | --- |
| `claude` | `claude` | `2.1.319` | **text-only** (default ON) | Hardened `--permission-mode dontAsk --strict-mcp-config` |
| `pi` | `pi` | `0.80.3` | **text-only** (default ON) | Version-pinned |
| `omp` | `omp` | `19.6.1` | **text-only** (default OFF) | Opt-in; escapes `@/abs/path` risk |
| `gemini` | `gemini` | `0.46.0` | none (refused) | Same-owner only |
| `grok` | `grok` | `1.0.3` | none (refused) | Same-owner only |
| `agy` | `agy` | `1.6.1` | none (refused) | Same-owner only; no verified tool-disable flag yet (#2744) |
| `codex` | `codex` | `0.159.2` | none (refused) | Same-owner `--sandbox read-only` |
| `droid` | `droid` | `0.53.0` | none (refused) | Same-owner `--disabled-tools execute-cli` |
| `amp` | `amp` | *unverified* | none (refused) | Flagged in UI as unverified |
| `legacy` | `cursor` | n/a (frozen) | none (refused) | Existing entries only |
| *custom* | `*.toml` | user-defined | none (refused) | `<data_dir>/harness-profiles/<name>.toml`; same-owner only, never run via shell |

### `x0x` registration & lifecycle actions
Every mutating action previews a **dry-run plan** first and requires explicit owner confirmation:
- **Install / Start `x0x` & `x0xd`**: detect missing binary or stopped daemon; pin-gated verified auto-install (checksum + signed manifest + Developer ID/GPG).
- **Discover & Register (`x0x setup` / `x0x harness enrol <label>`)**: generate sub-agent ML-DSA-65 key, mint v2 rider token, register with `x0xd` wake supervisor.
- **Re-enrol safety warning**: surface `x0x`'s behavior clearly — re-enrolling resets `foreign-wake` to defaults (`claude`/`pi` ON, `omp` OFF), so offer to preserve the owner's prior setting automatically.
- **Cross-owner toggle**: `x0x harness foreign-wake <label> on|off` and `x0x grant dm --harness <label>`.
- **Wake mode**: background auto-wake vs `--no-auto-wake` (event-stream / MCP push only, with 30s `harness_unread_manual_wake` alerts).
- **Observability**: `x0x harness list`, `who`, `status`, non-destructive `wakes` (`harness-wakes.jsonl`), `renew`, `remove`, `veto`, and `x0x setup --integrate <tool>` for MCP wiring.
- **Push-only invariant**: `x0x` installs **no polling hooks**; `x0x harness setup` removes legacy polling hooks from older x0x versions.

---

## 4. Multi-Machine & Provider-Agnostic Local Inference

`mootstone` makes **no hardcoded assumptions** about your hardware, inference server, or model family. Every user has a different setup — laptop + Ollama, dual-GPU Linux box + vLLM, workstation + `omlx` (e.g. DeepSeek / Qwen), or a trusted-friends mesh via `x0x-compute` — and all of them plug into the same role-based abstraction.

Reuses `x0x-compute`'s **3-layer identity model**:
- `machine_id` — concrete hardware serving inference or running harnesses (any Mac, Linux, or Windows box).
- `agent_id` — portable compute/harness agent identity.
- `user_id` — human owner/friend behind it.

### Generic role-based model routing
Instead of hardcoding models or forcing one model to do everything, users bind **any** registered endpoint + model ID to logical roles (and can swap them live or via an agent):
- **`planner` / `reasoner` / `critic`** — decomposes tasks, builds the execution DAG, audits tool results, decides `PASS` vs `RETRY`. *(Example preset: DeepSeek-R1 on a workstation, or a cloud reasoning model.)*
- **`executor` / `coder` / `tool_caller`** — fast deterministic JSON/MCP tool calling, code edits, structured extraction. *(Example preset: Qwen3-Coder on Ollama/vLLM/`omlx`, or a CLI harness.)*
- **`butler`** *(optional)* — small, fast intent router for natural-language commands. *(Example preset: `MiniCPM5-2B-Q4_K_M` via `llama-server`, the model validated by `fae-butler`.)*
- **`voice` / `omni`** *(optional)* — reserved for future speech/multimodal backends matching `fae-io-v1` extension points.

### Supported backend classes
1. **Direct loopback** (`http://127.0.0.1:<port>`) — any OpenAI-compatible server (`Ollama`, `LM Studio`, `llama-server`, `vLLM`, `omlx`, `MLX`, `SGLang`, etc.).
2. **Trusted mesh (`x0x-compute`)** — remote machines owned by you or trusted friends, via capability gossip, slot reservations (`POST /v1/reservations`), and the OpenAI-compatible gateway (`/v1/openai/chat/completions`), strictly gated by `x0x` trust evaluation over both `agent_id` and `machine_id`.
3. **Optional opt-in cloud endpoints** — never required for `x0x` compliance; explicitly labelled as leaving the local machine and governed by policy/egress rules.
4. **Machine role reservations** — nodes can advertise roles/reservations (e.g. `inference`, `ci-build`, `general`) so an agent doesn't silently load heavy weights onto a machine reserved for builds or other work.

---

## 5. How `mootstone` Relates to `Fae`

### What `Fae` already is (`saorsa-labs/Fae`)
- **Pure-Rust security kernel** (`#![forbid(unsafe_code)]`, zero Python, zero native C build scripts):
  - `fae-membrane`: `DataTier` egress lattice, `UntrustedText`/`OwnerText`/`TrustedPrompt` compile-time taint barrier, 14 ReDoS-safe secret-redaction rules (including homoglyphs/ANSI/zero-width disguises).
  - `fae-gate`: `Origin × Effect × Taint` matrix, single-use Ed25519 `ActionCapsule`, fail-closed `0600` JSONL audit log with startup reconciliation, replay protection.
  - `fae-vault`: Encrypted local `redb` + XChaCha20-Poly1305 vault for memories, open loops, and replay tracking.
  - `fae-x0x`: Loopback-only HTTP/1.1 client with closed route allowlist.
  - `fae-butler`: Small-model intent classifier (`{"intent","more"}` only — verbatim span extraction, cannot invent recipients or payloads).
  - `fae-io-v1`: UI-free NDJSON wire protocol with `shown_sha256` and reserved speech extension points (`Via::Speech`, `State::Listening`, `State::Speaking`).
- **`ui/fae-ui`**: A minimal macOS-only menu-bar front end (Glyph / Bar / Stage) written in Blood `0.0.22` + Objective-C shim that simply drives `fae --jsonl --confirm-notes --live`.

### Verdict: Yes — `mootstone` should be the interface `Fae` uses
**Do NOT rewrite Fae's security kernel in Blood.** Blood `0.0.28` is pre-alpha and its crypto/TLS packages are unaudited, whereas Fae's Rust kernel is audited, `#![forbid(unsafe_code)]`, and holds hardened cryptographic/taint invariants.

Instead, adopt a clean **two-tier architecture**:
```
┌────────────────────────────────────────────────────────────────┐
│            mootstone  (Blood 0.0.28, native UI)          │
│  ┌──────────────┐ ┌──────────────┐ ┌────────────┐ ┌─────────┐  │
│  │ Glyph / Bar  │ │ Agent Roster │ │  Approvals │ │ Routines│  │
│  │ & Chat Panel │ │ & Discovery  │ │  & Stage   │ │ & Mesh  │  │
│  └──────┬───────┘ └──────┬───────┘ └──────┬─────┘ └────┬────┘  │
│         │                │                │            │       │
│  Control Plane & MCP Config Engine (agent-configurable)        │
└─────────┼────────────────┼────────────────┼────────────┼───────┘
          │ fae-io-v1      │ loopback HTTP  │ x0x-compute│ CRDT /
          │ (NDJSON stdio) │ SSE / WS       │ HTTP/gossip│ CLI
          ▼                ▼                ▼            ▼
     ┌─────────┐      ┌─────────┐     ┌──────────┐  ┌──────────┐
     │   Fae   │      │  x0xd   │     │ MacStudio│  │ Symphony │
     │ (Rust)  │      │ (Rust)  │     │ DeepSeek │  │  (Rust)  │
     │ vault + │      │ P2P +   │     │  / Qwen  │  │  tasks + │
     │  gate + │      │ harness │     │  server  │  │ handoffs │
     │membrane │      │  + exec │     └──────────┘  └──────────┘
     └─────────┘      └─────────┘
```
- **Fae** stays the small, rock-solid **Personal Assistant & Security Gate Engine** (secret redaction, taint tracking, encrypted memory, signed action capsules, speech-ready `fae-io-v1`).
- **`mootstone`** becomes the **single cross-platform Blood command interface** — replacing the need for a separate macOS-only `fae-ui` over time while adding full multi-agent, multi-machine, local-model, and harness-registration capabilities.
- **Stage approval semantics inherited directly from `fae-ui`**: `shown_sha256` digest check before rendering, **400 ms keyboard lock**, **scroll-to-end required**, held key never counts, `Decline` always available, `Esc`/`Not now` keeps Glyph pending.

---

## 6. Agent-Configurable Control Plane

Every setting in `mootstone` is structured, versioned, and inspectable/editable by an authorized agent via MCP tools:
- `inventory.discover` — scan local harnesses, versions, custom TOML profiles, local LLM endpoints, and `x0x` status.
- `harness.plan_enrol` / `harness.enrol` / `harness.remove` / `harness.set_foreign_wake` — manage `x0xd` harness registrations (with dry-run preview).
- `models.list` / `models.register` / `models.assign_role` — bind DeepSeek/Qwen/remote `x0x-compute` endpoints to Planner/Executor/Critic/Butler roles.
- `policy.list` / `policy.draft` / `policy.dry_run` — edit Cedar-style forbid/permit rules and test against past actions before applying.
- `settings.get` / `settings.update` — configure approval modes, wake policies, routines, and UI layout.
- `templates.list` / `templates.instantiate` — create new agent/coworker setups from reusable templates.

**Safety invariant**: Any agent call that *weakens* security (enabling `Auto` or `Skip approvals`, turning ON `foreign-wake`, widening `exec-acl`, registering an unverified adapter, or adding a remote inference endpoint) **always** emits a `Stage` confirmation card showing the exact before/after diff. Background routines can never approve or relax policies.

---

## 7. Full `x0x` Compliance Checklist

1. **Zero servers, zero federation, zero required cloud APIs** — all P2P, gossip, CRDTs, and MLS run through local `x0xd`.
2. **Loopback-only `x0xd` (`is_loopback`)** — accept only `127.0.0.1`, `localhost`, `[::1]` (prefer IP literals); reject remote hosts, `@` userinfo, and invalid ports so `api-token` never leaves the machine.
3. **Short-lived WebSocket tokens** — exchange via `POST /auth/session` (10 min TTL) for `/ws?token=...`; never put durable `api-token` in a URL.
4. **Untrusted-text sanitization (`clean`)** — strip ASCII/C1 controls, zero-width/bidi/BOM scalars, and cap display lengths on all peer-supplied strings before rendering.
5. **Neutral writer provenance** — verified ML-DSA-65 writers show attribution; `Unverified`, `Unsigned`, and `Invalid` collapse identically to `"Unknown writer"`.
6. **Push-only harnesses** — never install inbox polling hooks.
7. **Auto-install `x0x`/`x0xd` if missing** — pin-gated verified download (checksum + signed release manifest + Developer ID/GPG).
8. **Verified self-upgrade** — monotonic sequence numbers, expiry checks, ML-DSA-65 signature verification, startup journal recovery, post-render health confirmation, and rollback.
9. **Fail-closed OS sandboxing** — `sandbox-exec` Seatbelt (macOS), `bwrap` (Linux), AppContainer/LPAC (Windows) when launching local CLIs outside `x0xd`.
10. **Code that changes often runs apart** — a page can be filled by a program in a process of its own, inside the sandbox of rule 9, that speaks only `fae_ext_v1` over a pipe (`packages/ext_wire`, `packages/ext_host`). A piece on the pipe is `"MS"`, the version of the framing, the format of the body, a number and a length, then the body; whoever reads it judges the head before waiting for the body. The app asks and the program answers, one question at a time; unasked it may only make a proposal or say how it is, four times a minute, and the app does nothing with either yet. Before a question it can be told which of your machines are here, if it needs that, and its answer can carry one line beside its page. One small app that you had made yourself goes on like that while MootStone is open (`apps/mootstone/watch.blood`): what it needs is a list beside its program, its line stands on Fae's page under a name that it cannot change as it goes and is read by no model, and after three ends in a minute it rests and says that nobody is watching. An app from a friend gets only its page. Anything late, unasked, too long or of another version ends the program, and never the app. Approval cards, drawing, the sandbox and every decision stay in the app. Not covered: neither macOS nor Linux limits here how much memory such a program takes; a child of it that leaves its process group on macOS, or one that hangs while the app is killed there, is not ended. The app's own screens (`apps/mootstone`, `packages/loch`, `packages/home`) still run in the app itself, except for a look that you asked for: the changed program draws the loch, and on the page beside it the ground, the kinds, the buttons under the title, what is said and the pills, in a process of its own (`mootstone.skin`), in the same sandbox, and what it drew comes over a pipe as a list of parts (`packages/sheet`). The app checks every part and places it. It always draws the title and its marks, warnings, calls, Fae's question, the line you write in and every piece with a box or a button for one thing itself, and speaks only of the page that is open. A button that does something comes back as a number; the app alone knows what that number does, and writes and speaks its own name on it. What stands with such a button may not cover, squeeze or fade it. The page where looks are put on and back, a very long one, and one with two buttons of one name are never told to a look, and are drawn plain. A look that does not answer within half a second, ends, draws what is not allowed or leaves out a piece of the app is ended, and the app draws all of it itself again. The look learns what stands on the open page, but never what you type, and the folder it may write in is emptied before it starts. A look that changes what the app draws itself, or the page of a program apart, still takes the place of the whole program (`packages/change/part.blood` tells which). You can see plain MootStone beside a look that you wear, as it is at this very moment, because the app draws it itself: nothing is started and nothing you typed is lost. Taking a look off works the same way, also while another one is being made. When something is wrong you see it without the look first and say yourself whether that is where it comes from; only then is the look mended, by a change of its own that is measured against plain MootStone and never against the faulty one. The agent that makes a look sees pictures of the invented home, never of yours. Before a look is shown, the app draws the invented home in some seventy ways and compares each with what it knows of that home (`mootstone.looking`): numbers, who is here and who is missing, marks, questions with both answers, names, and what can be read. A look that says something untrue about a person, a mark or a question is not shown at all; what is only unlovely is told. Not covered: a look that takes the place of the whole program can only be compared by opening a new window. These checks know only the invented home and the kinds of mistakes that they look for, so you still see each look before you keep it.
11. **No unaudited crypto in Blood** — delegate all cryptographic operations, signing, verification, TLS, and encrypted storage to `x0xd` and `Fae`.
12. **What you changed lives through updates** — a new version of MootStone never waits for your looks. While it lies ready it fits them to itself, and else does so once it has shown that it works. A look is known by the text of the files beneath it and with it; `packages/change/carry.blood` puts that together with the new code piece by piece, and guesses nothing where both changed the same place. It is then built, drawn in every view of the invented home, and compared with what it did when it was made (`apps/mootstone/likeness.blood`). Only one that still does the same is put on. The others rest: nothing of them is deleted, and one line asks whether an agent shall make them again. Each version keeps its own programs under `changes/other`, so going back has everything as it was (`apps/mootstone/lasting.blood`). Shift held at the start is MootStone without any look.
13. **The same looks on all your machines** — the newest press counts, by a counter and the machine's x0x agent and never by a clock (`apps/mootstone/alike.blood`). One file goes over x0x's file transfer, only between machines that x0x has proven to be yours, and never a program in it: every machine puts the looks into its own code, builds and checks them itself, under the same rules as what an agent wrote. A machine that has all of it passes it on, and one that may have missed something asks. Where a look does not work, that machine keeps what it had and says so once. "Not on this machine" ends it there.
14. **A look from a friend knows nobody** — it draws the loch and never a page, in a process of its own. Every name, line and id is replaced before it is asked (`apps/mootstone/veil.blood`): each letter by one that stands for it once, so that the look can place, cut and enlarge a name without reading it. The window puts the letters back only in the order in which they were told, compares the drawing with what MootStone itself would draw at that moment, and draws the names, the marks and what people go by ("wrote to you") itself, over all else. A drawing with a mark that is missing, moved, hidden or made up, a name at another house or a left-out "wrote to you" ends the look. What it cannot notice is a painting that only resembles a mark somewhere else. A look that can send something, which are its faces, is held to the same.
15. **A model on this computer can write a look** — whatever answers on `127.0.0.1` at the usual places of llama-server, LM Studio, Ollama and vLLM, or at an address that you gave (`packages/home/near.blood`), is asked with words alone: it has no tools and no files. It writes when no company was ever agreed to, or when you choose it, and never where more than a look is wanted. One that came to nothing goes behind the others. Nearly all of its time goes into reading, so on the mains it reads the part that is the same for every wish from your first letter on, and stops when you close the bubble (`apps/mootstone/near.blood`). A server that says it read less than it was given is not believed. Whether a server hands words on to another computer is known only of Ollama, which says so, and those models are left out. It cannot see its work, and the strip above the new look says that.
16. **Where a look is built** — in a fence without network and without your files: `sandbox-exec` on macOS, `bwrap` on Linux, where only the system, the tools of Blood and two folders are laid in (`acp.fence.shut`), tried before anybody is asked. Linux also needs what MootStone itself is built with there (see `scripts/setup-ci.sh`), and coding agents are not used there yet, because `bwrap` cannot forbid a file that does not exist yet. Windows builds no looks: it has no such fence here, it may refuse a program that was only just built, and Blood cannot link a window for WebAssembly yet. Wishes are kept there, and sizes and order work. `scripts/try-look.py` does all of it once, with a pretend model or a real one.
17. **Speech is text before Fae sees it** — `apps/mootstone/listener.blood` looks at two keys and holds the microphone, `mootstone-ear` (`ear/ear.c`, on transcribe.cpp) turns sound into words in a process of its own, and Fae gets a line of text with `"via":"speech"`, which by her own rules can read and draft but never approve. Only modifier keys and a count of other presses are read, so there is no permission to watch the keyboard, and nothing is typed anywhere, so there is none to control the computer. On Windows held keys are looked at with `GetAsyncKeyState` and other presses are counted from Raw Input; there is no hook. On X11 it is the same with `XQueryKeymap` and raw events of XInput. On Wayland there are only the two shortcuts that the desktop's GlobalShortcuts portal lets the person choose, and never the devices themselves, because reading those would let every program of that person read all that is typed. Where a window over other apps would take the keyboard, which is GNOME on Wayland, a notice of the desktop stands in for the mark. The mark over other apps comes up with the microphone and stays as long as it is open, and what lay in the box from before can be sent from there only when all of it is shown. The recogniser is started once with the app, so that the first words are quick, ends itself after five quiet minutes, starts again when you speak, and gets nothing but sound over a pipe. Its model is one file whose hash is built into the app (`packages/mind/single.blood`).
18. **A model on your own machines can make an app** — it gets hands for it (`hands`, in a repository of its own): it reads, writes and runs in one passing folder, inside `sandbox-exec`, without network and without your files (`apps/mootstone/smith.blood`). What such an app needs lies in MootStone itself (`apps/mootstone/kit.blood`, written by `scripts/kit.py`), so nothing is fetched. It is done only when `bin/panel` was built from what lies there and its tests pass, and only then does it take the place of what was there. So nobody is asked about its steps. On another machine only the model runs: the words go there over a way that x0x opens for the job and MootStone closes after it, and the work is done here. Not on Linux, where nobody has tried that fence with it, and not on Windows. `scripts/try-app.py` does all of it once, with a pretend model or a real one.

---

## 8. Blood `0.0.28` Upgrade & Compatibility Notes

Latest release from [`anomalyco/blood`](https://github.com/anomalyco/blood): **`v0.0.28`**.

Key differences in `0.0.27`–`0.0.28`:
- **Minimum checkout pin** raised to `0.0.28`; `CACHE_FORMAT` 47, `WIRE_VERSION` 33, `FORM_VERSION` 5, `hot_state_abi` v14, `HOT_LEASE_UNWIND_ABI` 2.
- **Root `Grant` `source` field (`0.0.27`):** `workspace.blood` grants declare `source: .Blood`.
- **Explicit `tls.Tls` capability (`0.0.27`) & AWS-LC static TLS 1.3 (`0.0.28`):** HTTP clients (`http.ClientFetch`, `http.Client.Reactor`, `http.Client.Live`) and `http.Socket` require `tls.Tls` in `needs`. Executable wrappers (`apps/mootstone`, `apps/fetch_model`, `apps/find_models`, `apps/measure_model`) provide `tls.awslc.Sys` + `tls.awslc.Live` (pinned static AWS-LC, no system OpenSSL); library packages stay FFI-free, declaring `tls.Tls` in `needs` (with `tls.Disabled` in loopback-only tests).
- **Ownership settling (`0.0.27`):** mutated `str` locals initialized from literals settle as owned (`packages/home/lend.blood`).

Earlier differences from `0.0.23` to `0.0.26` (published `2026-12-28T19:13:20Z`):
- **Minimum checkout pin** raised to `0.0.26`; `CACHE_FORMAT` 43, `WIRE_VERSION` 32, `FORM_VERSION` 5, `hot_state_abi` v13.
- **Modular `pkg/ui` (`0.0.24`) & explicit deps (`0.0.26`):** `pkg/motion`, `pkg/color`, and `pkg/gpu` were split out of `pkg/ui` in `0.0.24` (`#6206`, `#6528`, `#6461`), and `0.0.26` rejects undeclared package references (`#8925`); `apps/mootstone/package.blood` declares `motion` directly and uses `motion.*` via `blood rewrite --to 0.0.26 --from 0.0.23`.
- **Stricter borrowed-view ownership (`0.0.24`):** taking owned parts from borrowed `for` elements or `match` scrutinees requires `.clone()`; writing through a read-only view requires `.view_of_mut()`.
- **`std.sys.IoKind.NotPermitted` (`0.0.24`):** `EPERM` maps to a distinct `IoKind.NotPermitted` variant rather than `IoKind.Denied` (matched alongside `.Denied` at process-spawn and lock error sites in `x0x_base` and `live_runtime`, as well as in `fixtures/hostile-probe`).
- **`v0.0.23` backfill (`0.0.24` notes):** macOS `View.text_field` claims `Up`/`Down` (use `View.on_key`, `#4975`).
- **Pattern & runtime changes (`0.0.26`):** `{ CONST }` in struct/variant patterns always binds a local variable (`#7118`, write `{ CONST: CONST }` to match a constant); `blood daemon` removed (`#9314`); `std.Storable` bounds added to generic collection/UI/HTTP helpers; `in_clip` culls non-finite strokes.
- **Migrations:** `blood rewrite --to <ver> --from <ver>` applies bundled rename/note rules and raises the `workspace.blood` pin.

Keep older toolchains installed if needed for other repos, and pin `0.0.28` explicitly in `mootstone`.

## 9. Brand & Colour Scheme — Loch & Sandstone (Standing Rule)

All Saorsa Labs / MootStone UIs use the **Loch & Sandstone** Scottish pastel colour scheme (light mode is the **lead look**, with paired dark mode supported alongside it; WCAG 2.2 AA/AAA verified):

- **Light (lead):** bg `#F7F4EE`, alt/rail `#ECE7DE`, surface `#FCFBF8`, hover `#EEF3F2`, statement `#DFECEB`, ink `#213034`, muted `#415358`, loch-teal accent `#256265`, primary CTA `#245B5E` / `#F9F7F3`, heather dusk-blush `#8C4E51`, hairline `#D5CFC4`, UI border `#68787A`.
- **Dark (paired):** bg `#172225`, alt/rail `#1D2B2E`, surface `#233337`, hover `#2A3D42`, statement `#213336`, ink `#F2F1EC`, muted `#C4D2D3`, loch-teal accent `#8ECAC8`, primary CTA `#8CC7C5` / `#162326`, heather blush `#E3B2A8`, hairline `#314448`, UI border `#7D979A`.
- **Never** fall back to generic dark navy or bright neon accents.
