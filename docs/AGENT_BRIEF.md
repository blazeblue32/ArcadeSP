# ArcadeSP: agent brief

Fork: https://github.com/blazeblue32/ArcadeSP, branch `fix-exit-hang`
Upstream: https://github.com/ShinyWasabi/ArcadeSP (v1.4, commit `7d50b76`)

ArcadeSP is a Script Hook V `.asi` that ports GTA Online's arcade into story mode. It runs GTA Online scripts (`am_mp_arcade`, `arcade_seating`, `am_mp_arcade_fortune_teller`, …) in single player and replaces their network natives with single-player versions (`src/Hooks.cpp`).

## The user's setup

- GTA V **Legacy 1.0.3889.0**, Steam, on Linux (CachyOS) through **Proton** (GE-Proton 11-1)
- Script Hook V 3889.0.1158.13
- Visual C++ runtime in the Proton prefix: **14.44.35211** (`msvcp140.dll`, `vcruntime140.dll`)
- Other mods: LSPDFR 0.4.9 (RAGE Plugin Hook), LSPDFR Enhanced Reborn, ScriptHookVDotNet Enhanced, OpenIV.asi with a `mods` folder, several limit adjusters. It is not a clean install.
- Mod log: `ArcadeSP.log` in the GTA V folder. The logger flushes every line.

## Done so far (branch `fix-exit-hang`)

1. **Exit hang fix** (commit "Fix infinite black screen when leaving the arcade")
   - Symptom: pressing E at the exit fades to black forever; the log stops at `FadeIn: Faded in, arcade is ready.`
   - Cause: `Cleanup(false)` calls `am_mp_arcade`'s own cleanup function (new in 1.4), and `ScriptFunction::CallImpl` loops while that function yields, which in SP never ends.
   - Fix: `ScriptFunction::CallWithTimeout`; the cleanup gets 10 s, then the thread is killed and the exit carries on. Fade-out waits also time out (5 s), launch waits time out (15 s), and null checks were added after `START_NEW_SCRIPT…`. In `READY`, if `am_mp_arcade` has died, the mod forces cleanup. Also fixed include case `scrNativeCalLContext.hpp`.
   - **Tested in-game: it does NOT fix the hang.** Log from that test (`ReadScript` lines removed):
     ```
     [05:32:30] UpdateEntry: Player is in angled area, fading out.
     [05:32:31] FadeOut: Faded out, launching script.
     [05:32:31] LaunchScript: Script launched, fading in.
     [05:32:33] FadeIn: Faded in, arcade is ready.
     (user pressed E at the exit, stuck loading; game closed 05:34:04)
     ```
     No line from `Cleanup()` was logged: not `Fade out timed out`, not `am_mp_arcade cleanup timed out`, not `Cleaned up script.` With the new timeouts, `Cleanup(false)` would have logged within 5–10 s, so **the mod never reached `Cleanup()`**. The cleanup timeouts are still worth keeping, but the real hang is elsewhere.
   - Hypotheses to test, in order:
     1. **A per-frame `ScriptFunction::Call` into `am_mp_arcade` never returns.** `UpdateArcade()` calls ~13 `Maintain*` functions every frame through `CallImpl`, which loops while the called function yields. If one of them starts GTA Online's own exit or transition when the player uses the door (for example `MaintainControls` or `MaintainScriptEvents`), and it waits for something that never happens in SP, the whole mod is stuck in that call. `UpdateExit()` then never runs, and the game script shows its loading spinner.
     2. **`am_mp_arcade` handles the exit itself**, so the screen goes black from the game script, not from ArcadeSP, before `UpdateExit()` sees the E press.
   - **Next step:** add a `LOGF` before and after every `ScriptFunction::Call` in `UpdateArcade()` and `UpdateExit()` (only when a call takes longer than a frame, or behind a debug flag, so the log doesn't flood). Also log when `UpdateExit()` sees the control press. One reproduction then shows which call doesn't return. A general safety net: give each per-frame `Maintain*` call a timeout via `CallWithTimeout` and force cleanup if one times out.
   - Comparing with 1.3.1 (commit `a2a9d1f`), where a user reports no exit hang, may show what 1.4 added that triggers it, for example the newly maintained laptop, chairs, bar or high-score functions.
2. **GitHub Actions build** (`.github/workflows/build.yml`)
   - `ScriptHookV.lib` isn't in the repo, so the workflow generates it from `lib/ScriptHookV.def`. That file lists all 24 exports of the user's `ScriptHookV.dll`; the 21 names the mod imports were checked against the DLL.
3. **Static C++ runtime in CI** (commit "Build: link the C++ runtime statically")
   - `windows-latest` now builds with VS 2026 / MSVC 14.52 (build 37029). With `/MD`, that `.asi` crashed on start in the 14.44 prefix: it crashed in the first `std::ofstream` write in `ScriptMain`, before anything was logged.
   - CI now writes a `Directory.Build.targets` setting `RuntimeLibrary=MultiThreaded`, and checks with `dumpbin /dependents` that only `ScriptHookV.dll` and `KERNEL32.dll` are imported.

## Task 1: build with the same compiler as the original

The user wants builds made with the **same toolchain as the original 1.4 release**:

| | Original 1.4 `ArcadeSP.asi` |
|---|---|
| Compiler | MSVC **14.44** (Rich header build **35222**), i.e. VS 2022 17.14 |
| Toolset | `v143` (from `ArcadeSP.vcxproj`) |
| Runtime | `/MD` (`MultiThreadedDLL`): imports `MSVCP140.dll`, `VCRUNTIME140.dll`, `VCRUNTIME140_1.dll` |
| Config | `Release|x64`, C++20, PCH `Common.hpp` |

### On GitHub
- Use `runs-on: windows-2022`, not `windows-latest` (that has VS 2026).
- Pin the toolset: `ilammy/msvc-dev-cmd@v1` with `toolset: 14.44`, and pass `/p:PlatformToolset=v143` to msbuild.
- Verify in the log that `cl` reports version **19.44.x**. If 14.44 isn't installed on the image, install that MSVC component with the VS installer first, and confirm its component ID with `vs_installer` or the image's software list.
- Once the compiler matches, drop the `Directory.Build.targets` `/MT` step, so the runtime setup matches the original (`/MD`). The 14.44 build runs on the user's 14.44 runtime, as the original does. Keep a check that fails the build if `cl` isn't 19.44.
- Optional: compare the new `.asi`'s Rich header with the original's (build IDs 35207, 35222, …).

### Locally (Linux), if preferred
Install `clang`, `lld` and `xwin`, then run `xwin --accept-license splat`, pinning the CRT/SDK to 14.44 if `xwin` supports it (check `xwin --help`). Build with `clang-cl` and `lld-link`, generating `ScriptHookV.lib` with `llvm-lib /def:lib/ScriptHookV.def /machine:x64`. This uses Clang, not MSVC, so it can't be an exact match; prefer GitHub for that.

## Task 2: official bug "Sitting on the couch may cause the player to become stuck"

Decompiled reference: https://github.com/root-cause/v-decompiled-scripts (commit `7a800e3`), `arcade_seating.c`.

The couch uses network synced scenes, roughly lines 391880–391975 and 392280–392295:
```
NETWORK_CREATE_SYNCHRONISED_SCENE(pos, rot, 2, /*holdLastFrame*/ true, /*looped*/ false,
                                  /*phaseToStopScene*/ 1f, /*phaseToStartScene*/ 0f, /*rate*/ 1.12f)
NETWORK_ADD_PED_TO_SYNCHRONISED_SCENE(PLAYER_PED_ID(), scene, dict, anim, 2f|4f, -1000f|-1.5f, 9, 0, 1000f, 0)
NETWORK_START_SYNCHRONISED_SCENE(scene)
```
The script then advances on `IS_SYNCHRONIZED_SCENE_RUNNING` + `GET_SYNCHRONIZED_SCENE_PHASE` (≥ 1.0 in state 6, ≥ 0.7 or anim events `BREAKOUT_FINISH`/`BREAK_OUT` in state 8), and on `GET_SCRIPT_TASK_STATUS(…, SCRIPT_TASK_SYNCHRONIZED_SCENE)` being 0 or 1.

How the mod emulates these (`src/Hooks.cpp`):
- `NetworkCreateSynchronizedSceneDetour` reads `phaseToStopScene` but **ignores it** ("no equivalent for this?"). It does pass `holdLastFrame = true`, so in SP the scene holds the last frame and never stops by itself. **Lead:** emulate the stop phase, e.g. store it in `SyncedSceneInfo` and, each frame, stop the scene and release peds once its phase reaches it, or turn off hold-last-frame when it is ≥ 1.
- `NETWORK_START_SYNCHRONISED_SCENE` is a no-op, so the SP scene starts running when it's created, not at start. Here create/add/start happen back to back, so this probably doesn't matter for seating, but it may elsewhere.
- `NetworkStopSynchronizedSceneDetour` calls `CLEAR_PED_TASKS_IMMEDIATELY` on every ped in the scene, including the player.
- `g_Scenes` entries are only erased on stop, so scenes that are never stopped stay in the map.
- Other natives the seating script uses that aren't hooked: `NETWORK_IS_IN_MP_CUTSCENE` (58×), `NETWORK_SET_IN_MP_CUTSCENE` (18×), `NETWORK_IS_ACTIVITY_SESSION` (171×), `NETWORK_IS_FRIEND`, `NETWORK_SET_IN_FREE_CAM_MODE`. Check whether any gate the "get up" path.

**Before changing behaviour, add debug logging:** log every hooked synced-scene call with its arguments, plus per frame the player's scene ID, phase, `IS_SYNCHRONIZED_SCENE_RUNNING`, script task status and the seating state, so the user can reproduce the bug once and send `ArcadeSP.log`. Then fix from the evidence.

## Task 3: official bug "Madam Nazar's body and mouth animations do not play correctly"

Reference: `am_mp_arcade_fortune_teller.c` (same decompiled repo). **She does not use synced scenes.**
- Lines ~1150–1196: `TASK::PLAY_ENTITY_SCRIPTED_ANIM(fortuneTellerEntity, &low /*body*/, &mid /*mouth*/, &high, 0.125f, 0.125f)`
  - The body clip is set up just above line 1170. The mouth clip is dict `func_7(...)`, anim `"prop_mouth_loop"`, flags **289**, blends 0.125.
- Lines ~1142–1144 and 1226: `PLAY_ENTITY_ANIM(entity, "prop_body_loop_intro", dict, …)` and `GET_ENTITY_ANIM_CURRENT_TIME`
- Lines ~652–656: `STOP_ANIM_PLAYBACK(entity, 1, true)`, `STOP_ANIM_PLAYBACK(entity, 0, true)`, then `PLAY_ENTITY_ANIM(…"prop_body_loop_outro"…)`
- Line ~2814: `GET_SYNCHRONIZED_SCENE_PHASE(NETWORK_GET_LOCAL_SCENE_FROM_NETWORK_ID(<player's scene>))`, which is the player's coin interaction; this one is a network scene.

None of these natives are hooked, so the fault is in how they behave in SP for this object (entity ownership or control, network-only flags, or the scripted-anim struct). As with the couch, start with logging: each frame, `IS_ENTITY_PLAYING_ANIM` for the body and mouth clips and their current times. Note that the `ScriptFunction` wrapper is involved: `MaintainFortuneTellerCreation` is called into `am_mp_arcade`. Also check what `am_mp_arcade_peds` / `am_mp_arcade` do to the Nazar entity.

## Ground rules from the user

- Work on the fork. **Don't post to the upstream repo**: the issue draft (`ISSUE.md`, kept with this brief) is for the user to review and post. Update it with whatever you confirm.
- No installer commands with silent switches; the user runs installers with their normal window.
- Small, testable steps: one change per build, with logging that confirms what happened.
- Every build needs an in-game test by the user (enter, play a cabinet, sit on the couch, visit Nazar, leave), followed by reading `ArcadeSP.log`.
