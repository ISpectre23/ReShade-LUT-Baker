# AGENTS.md

Instructions for AI coding agents working in this repository. People are welcome to read it too.

ReShade LUT Baker is a ReShade add-on, written in C++17, that bakes the color grading of selected ReShade techniques into a 3D LUT. It exports CUBE and PNG, plus the native LUT formats of supported games, currently Monster Hunter Rise and Monster Hunter Wilds. The maintainer directs the work and reviews every change from the files themselves, so report exactly what you did.

Your task brief comes first. Earlier results are in `archive/`, such as `archive/handoffs/`; read the ones your brief points to. Then read:

- `README.md`: what the add-on does and how it is used.
- `BUILDING.md`: build, dependencies, tests, validation tools and the release checklist.
- `docs/MONSTER_HUNTER_RISE.md` and `docs/MONSTER_HUNTER_WILDS.md`: how each game's LUT is graded, baked and loaded, and the exact file format. Read the guide for the game your task touches.
- [ReShade's add-on API](https://github.com/crosire/reshade/blob/18deaa52de0c425a78b329e9cb3c497281cd00ec/REFERENCE.md): the API the add-on is built on. See the section below.

## Ground rules

- Don't commit, push, create branches or tags, or rewrite Git history. The maintainer commits by hand. Leave your changes in the working tree and list them in your report.
- Change only what the task asks for, one feature or fix at a time. If you spot something else worth fixing, report it instead of fixing it.
- Don't delete or move files the task doesn't cover.
- Don't change these unless you're asked to: `LICENSE` and the License section of the READMEs, the add-on's name, author and description exported in `addon.cpp`, the logo (`docs/images/`, and `draw_mark` in `addon.cpp`, which follows `docs/images/mark.svg`), the README tagline, and the version in `src/version.hpp`.
- Keep each file's line endings. The Wilds test fixtures are stored byte for byte (`-text` in `.gitattributes`).
- The repository is public. Tracked files never contain absolute local paths, local account names, machine-specific values, game dumps or files from other mods. The only game data in the repository is CommonHDR in `fixtures/`, with its notice. Don't add more.
- Images added to `docs/` carry no embedded metadata, such as EXIF or C2PA manifests.
- `archive/` is local and ignored by Git. Reports, measurements, captures, probes and scratch scripts go in `archive/analysis/<topic>_<yyyymmdd>/`.
- `build/` belongs to the maintainer. Build into your own folder, such as `cmake-build-<topic>/`, which Git also ignores.

## Facts and research

- Only measured facts count. Measure before you assume. What the maintainer sees in the game counts as an observed fact, but its cause still has to be verified.
- Treat an observed behavior as evidence, not as proof of its cause. Keep four things apart, in your notes and in your report:
  - observations: what you saw, and under which conditions;
  - verified facts: what a measurement, a test or a read-only probe confirmed;
  - hypotheses: explanations that fit the observations but haven't been verified;
  - conclusions: what you decided, and which verified facts it rests on.
- A game format is only described as a fact once it's checked against files the game produced and loaded. Document every field you rely on in that game's guide.
- Other tools and mods are for research only. Study how they read or write a format, but don't copy their code or files, and check their license before borrowing a distinctive idea. If a feature uses another project's values or data, say so in your report so it can be credited.

## ReShade add-on API

Always check ReShade's add-on API before you write or change code that talks to ReShade, and follow it.

- The add-on is built against ReShade 6.8.0 (add-on API 20), at the commit pinned in `CMakeLists.txt`. The reference is [REFERENCE.md](https://github.com/crosire/reshade/blob/18deaa52de0c425a78b329e9cb3c497281cd00ec/REFERENCE.md) and, above all, the comments in the headers of that commit (`include/reshade.hpp`, `reshade_api*.hpp` and `reshade_events.hpp`). The [generated documentation](https://crosire.github.io/reshade-docs/) follows the latest ReShade: where it differs from the pinned headers, the headers win.
- Read the event's documentation before you register a callback: when it runs, on which thread, and whether it can run again before the call that triggered it returns.
- Prefer the approach the API recommends over one that only seems to work.
- If existing code doesn't follow the API, report it instead of changing it, unless your task covers that code.
- If the documentation doesn't cover a case, check ReShade's source at the pinned commit and say in your report what you based your choice on.

## Code

- `src/addon.cpp` is the only file that uses ReShade or Dear ImGui. Everything else (formats, writers, settings, the Wilds conversion, Rehydrated detection) lives in the `reshade_lut_core` library, so tests can run without a game or a GPU. Keep new logic there whenever it doesn't need ReShade.
- A new source file goes in `reshade_lut_core` in `CMakeLists.txt`. A new C++ test goes in the test list in `CMakeLists.txt`. Python tests named `test_*.py` in `tests/` are found on their own.
- The bake never saves or changes the user's preset. Unsaved shader parameters, technique states and order are captured before ReShade recompiles, then restored and verified afterwards. If that recovery fails, the add-on says so. A change that touches this path keeps that behavior and its tests.
- Output is written through `write_file_atomic`: a temporary file in the destination, then a rename. Never write a partial file to the destination, and never replace an existing file without the user's choice in the overwrite dialog.
- Files are written on the writer thread, not in a ReShade callback or while the panel draws. Long work checks for cancellation, as the Wilds conversion does.
- Report errors in the Result section and through `log_message`. A failed bake writes no LUT. Never hide a failed settings recovery: it stays visible in Result and in the log.
- `src/wilds_lut.cpp` is compiled with strict floating point (`/fp:strict`, no fast-math or FMA contraction). Keep it that way: the regression test compares its output with the Python reference in `tools/wilds_reference_math.py`. `src/wilds_lut.cpp` and `src/wilds_lut.hpp` are the same files as Wilds Rehydrated's reference converter. Don't change them unless the task asks, and report any change so the mod can follow.
- The build checks the SHA-256 of `fixtures/CommonHDR.rgba16f` and `fixtures/f_v1.bin` before embedding them. Don't change these files.
- Keep these names in step with Rise Rehydrated and Wilds Rehydrated: the paths in `rehydrated_environment.cpp` that detect each mod (`reframework/autorun/<Mod>.lua`, `reframework/autorun/<Mod>/custom_luts.lua` and `natives/STM/<mod>/custom_lut`). The mods keep them for the baker. If a task needs to change one, stop and say so.
- Write code comments in plain English and explain why, not what. A developer who never followed the project must understand them. No version numbers, task names, agent names, tickets, TODOs, archive paths, measurements or team decisions.
- Match the surrounding code style.

## Performance

The add-on runs inside the game's process. Some of its callbacks run every frame, others on events such as an effect reload, and the panel draws every frame while the ReShade overlay is open.

- When no bake is pending, keep the per-frame work small. Don't add work to the per-frame callbacks that only a bake needs.
- Don't allocate or format text every frame where the value hasn't changed. Heavier lookups run once when they're needed, not every frame: the Rehydrated mods are detected once, in the frame where the user switches to a game format.
- During a bake, GPU work is submitted and its completion fence is polled on later frames, and conversion and file writing run on the writer thread. Don't add blocking waits to the render or overlay path. Two waits exist today: releasing GPU resources waits, with a time limit, for work still in flight, and tearing down a runtime waits for an unfinished CUBE, PNG or Rise writer. Teardown tries to cancel a running Wilds writer instead and lets its thread finish in the background. Once publishing has started, it can no longer be cancelled.
- A change made for performance needs a measurement before and after, with several repeats and their spread. Put the numbers in your report. If the gain is within the noise, revert the change.

## Writing

The maintainer reads every text you write and has corrected the same mistakes many times. These rules apply to panel text, messages, documentation, code comments, reports and your final reply.

### Every text

- Write for the person who reads it at that moment: a player in the panel, a user in the README, a developer in the code, the maintainer in your report. Give them what they need, in the order they need it.
- Lead with the point: what happened, what it means, what to do. Background comes after, if it's needed at all.
- Use plain words and short sentences, one idea per sentence.
- Be specific. Name the file, the setting, the label or the number. "Some details are unavailable" or "something went wrong" tells the reader nothing: say what is missing and what it affects.
- Use the exact label of anything the reader can see or click, such as **Replace file** or **Check settings**, and ReShade's own terms, such as texture search paths, Reload or Performance Mode.
- Keep implementation words out of user text: variable names, "payload", "fence", "backup generation", "the reload", "the search". Keep research notes out of it too, such as "profile observed in".
- One fact, one wording. When two places say the same thing, use the same sentence.
- Stay neutral about maturity: no "experimental", "untested", "needs validation" or "should work".
- No filler: no instruction to "check" something without saying what to look for, no repeating what a label already says, no "simply", "just" or "note that".
- Use American English in the repository. Don't use em dashes.

### Panel text

- Labels keep the exact technical term (CUBE, Clamp to 0-1, identity LUT) and a tooltip explains it in one short sentence. Don't replace a precise term with a vague plain-language one.
- Labels and tooltips are in sentence case. Buttons start with a verb, such as "Select active", "Replace file" or "Open output folder".
- Every option has a tooltip, set with `ImGui::SetItemTooltip` or `help_marker`. Say what the option does and what it costs.
- Use the colors in `addon.cpp` for what they mean: `color_success`, `color_warning`, `color_error` and `color_busy`. Secondary text uses the style's disabled text color. Don't add colors or fonts.
- Text shared by every format doesn't list formats or games. Anything specific to one game goes in that format's own text or its guide.
- Text that names something in Rise Rehydrated or Wilds Rehydrated uses the mod's exact label, such as LUT Manager, LUT replacement, Replacement LUT, Neutral or Refresh custom LUTs.
- The current labels, tooltips and documentation were reviewed with the maintainer. Rewording, moving or renaming them is the maintainer's call: propose it in your report instead.

### Messages in Result and the log

- Follow this order: what happened, whether a file was written, what to do next. For example: "The GPU did not finish the bake in time. No LUT was written. Try again when the export button returns."
- Say "No LUT was written" only when an export ran and failed. Leave it out of checks, cancelled dialogs and anything that never started an export.
- The next step is something the user can do in the panel or in ReShade, named by its label. "Wait and try again" needs a sign that tells them when.
- When the cause has a precise name, use it: "non-finite values (NaN or infinity)", "Windows error 5". Then give the action.
- Don't add messages or warnings for bugs in a specific ReShade version, or for rare cases an existing error already covers.
- List every new or changed string in your report, with where it appears. The maintainer approves them before a release.

### Documentation

- Documentation is lean and technical: what a feature does and how to use it, with exact labels. Leave out history and cases the panel already explains. Why someone would use a LUT or this tool belongs on the Nexus page, not in the repository.
- `README.md` stays general. It can name the supported games and their formats, but how to grade, bake and load a LUT for one game goes in that game's guide in `docs/`.
- `README.txt` ships in the release ZIP without `docs/`. Keep it in plain text, wrapped to 80 columns, and point to the guides on GitHub.
- The release checklist in `BUILDING.md` lists checks worth repeating for every release. Regression checks for one fix go in your report, not in the checklist.
- When a label or behavior changes, update the pages that describe it, among `README.md`, `README.txt` and the game guides, with the exact label. If the brief leaves documentation to the maintainer, don't edit it: list the pages that need an update in your report. The Nexus page and release notes live outside the repository: if a change affects what they say, list it in your report too.

### Reports and your final reply

- Write them in the language the maintainer used for the task.
- Open with the result in two or three sentences: what works, what doesn't, and what the maintainer has to do next, such as test something in game, make a decision or approve text.
- Write full sentences someone outside the code can follow. Explain a term the first time you use it if the maintainer may not know it, such as probe, mutation test or fence. Don't stack jargon or write in telegraphic fragments.
- Prefer short lists to large tables. Use a table only for a real comparison, and keep its cells short.
- Give numbers only when they support a conclusion or a decision, rounded and with their unit.
- When there is a choice, say which option you recommend and why, in one or two sentences.
- No self-praise or empty adjectives, such as "solid", "robust" or "comprehensive".
- Keep the final reply short, about 15 lines at most: the result, the add-on's path and SHA-256, the test summary, what to test first and a link to the report. The details stay in the report.

## In-game work

- Record the game, the graphics API, ReShade's version and whether the game outputs SDR or HDR with every test or measurement.
- For Wilds, follow the authoring setup in `docs/MONSTER_HUNTER_WILDS.md`. `tools/check_payload.py` only checks the reference cases listed in `BUILDING.md`. For an in-game export, that means an export of `real.cube` baked over Neutral, not an arbitrary grading.
- Before you install a test build, back up the player's ReShade preset, `ReShade.ini` and every installed file you replace, such as an existing `ReShadeLUTBaker.addon64`. When you finish, remove what you added, put the backups back, and list every file you installed with its SHA-256 in your report.

## Tests and builds

- For code changes, build and test as `BUILDING.md` describes, with your own build folder in place of `build`. CTest must pass before you hand work back.
- CTest leaves out the Python tests when it can't find Python 3.10 or newer, and the Wilds reference test when NumPy is missing, and still passes. Run them all, and if any were left out, say so in your report.
- Add or update tests for every behavior change, and check that each new test fails when you break the behavior it covers.
- The tests run without a game or a GPU, so they can't prove what happens inside ReShade. Use the release checklist in `BUILDING.md` to list what still needs an in-game check, and never report in-game results you didn't see.
- Release packages contain `ReShadeLUTBaker.addon64`, `README.txt` and `LICENSE`. Don't add files to them unless you're asked to.

## Report

When you finish, write a short report in `archive/analysis/<topic>_<yyyymmdd>/REPORT.md`, following [Reports and your final reply](#reports-and-your-final-reply), with:

- what changed, file by file;
- your findings, with observations, verified facts, hypotheses and conclusions kept apart;
- the tests you ran and their result;
- the ReShade API documentation you followed;
- before-and-after measurements, if the change can affect performance;
- the path and SHA-256 of any add-on you built and handed over;
- the files you installed in the game and their SHA-256, if any;
- what you verified in game and what you couldn't, including what still needs an in-game check;
- documentation outside the repository that may need an update;
- anything you noticed but didn't change.

If the brief splits the work into steps, stop at the report of the current step.
