**Title:** Infinite black screen when leaving the arcade (1.4, Legacy 3889)

**What happens**
Entering an arcade and playing the cabinets works. Pressing E at the exit fades to black and never fades back in. The game keeps running behind the black screen (other scripts keep working), so it isn't a freeze.

**Log**
`ArcadeSP.log` ends with:
```
[04:37:48][Script.cpp] FadeIn: Faded in, arcade is ready.
```
There is no `Cleaned up script.` after pressing E.

**Likely cause**
`Cleanup(false)` calls `g_Arcade.Cleanup()` (am_mp_arcade's own cleanup function, new in 1.4). `ScriptFunction::CallImpl` loops while the function returns `IDLE`, so if that cleanup keeps yielding in SP (presumably waiting on something that only happens in Online), the mod never reaches the teleport and `DO_SCREEN_FADE_IN`. Another user on the mod page reports the same exit hang and says 1.3 doesn't have it; 1.3.1 did its own cleanup instead of calling the script function.

**Suggested fix** (on my fork: https://github.com/blazeblue32/ArcadeSP, branch `fix-exit-hang`)
- Optional timeout for yielding script function calls; give am_mp_arcade's cleanup 10 s, then kill the thread and finish the exit as normal.
- Time out the fade-out waits (5 s) instead of waiting forever.
- Null checks after `START_NEW_SCRIPT_WITH_NAME_HASH_AND_ARGS` (the thread can be null when no free script stack of that size is left), and force cleanup if am_mp_arcade dies while in the READY state.

The timeout stops the hang but doesn't explain what the cleanup is waiting for; that may need a proper fix on your side.

**Setup**
GTA V Legacy 1.0.3889.0, Script Hook V 3889.0.1158.13, ArcadeSP 1.4. Also running LSPDFR 0.4.9 (RAGE Plugin Hook) and other mods, so this isn't a clean install; I can retest on a clean install if that helps.
