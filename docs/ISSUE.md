**Title:** Infinite black screen when leaving the arcade (1.4, Legacy 3889)

**What happens**
Entering an arcade and playing the cabinets works. Pressing E at the exit fades to black and never fades back in. The game keeps running behind the black screen (other scripts keep working), so it isn't a freeze.

**Log**
`ArcadeSP.log` ends with:
```
[04:37:48][Script.cpp] FadeIn: Faded in, arcade is ready.
```
There is no `Cleaned up script.` after pressing E.

**Cause: not confirmed yet**

`Cleanup(false)` in 1.4 calls `am_mp_arcade`'s own cleanup function through `ScriptFunction::Call`. Another user on the mod page reports the same exit hang and says 1.3 doesn't have it; 1.3.1 did its own cleanup instead.

What the decompiled script shows (root-cause/v-decompiled-scripts, commit `7a800e3`, which may be from an older game build than 3889):
- The cleanup function (`func_7910`) ends in `TERMINATE_THIS_THREAD()`.
- `am_mp_arcade.c` has only five `WAIT` calls, all in the entry function and the launch helpers. The cleanup function can't reach any of them, so it doesn't yield.

My first idea, that the cleanup keeps yielding in SP, therefore looks wrong. I tested a build that gives the call a 10 s timeout and it still hangs.

That test log has no line after entering. This does not show that `Cleanup()` was never reached: when the fade out works, nothing is logged until the script call has returned and a further `WAIT(2000)` is over.

Untested idea: the `TERMINATE_THIS_THREAD()` in the cleanup ends up terminating the mod's own Script Hook V thread instead of (or as well as) `am_mp_arcade`, so the mod never resumes to fade back in. That would fit the black screen, the missing log line and other mods carrying on. A debug build that logs each step and the thread states is waiting for an in-game test.

**Setup**
GTA V Legacy 1.0.3889.0, Script Hook V 3889.0.1158.13, ArcadeSP 1.4. Also running LSPDFR 0.4.9 (RAGE Plugin Hook) and other mods, so this isn't a clean install; I can retest on a clean install if that helps.
