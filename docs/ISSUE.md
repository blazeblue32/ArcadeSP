**Title:** Infinite black screen when leaving the arcade (1.4, Legacy 3889)

**What happens**
Entering an arcade and playing the cabinets works. Pressing E at the exit fades to black and never fades back in. The game keeps running behind the black screen (other scripts keep working), so it isn't a freeze.

**Log**
`ArcadeSP.log` ends with:
```
[04:37:48][Script.cpp] FadeIn: Faded in, arcade is ready.
```
There is no `Cleaned up script.` after pressing E.

**Cause**

On 1.0.3889.0 the current script thread pointer is at offset `0x2A48` in the game's thread local storage. ArcadeSP 1.4 assumes `0x2A50` (`scrThread::GetCurrentThread`), which on this build holds the "thread active" flag (value `1`).

So `ScriptFunction::Call` doesn't switch the current thread, and `am_mp_arcade`'s functions run as the mod's own Script Hook V thread. `Cleanup(false)` calls `am_mp_arcade`'s cleanup function, which ends in `TERMINATE_THIS_THREAD()` (`func_7910` in root-cause/v-decompiled-scripts, commit `7a800e3`). That ends the mod's thread instead of `am_mp_arcade`, so the next `WAIT` never returns and the screen is never faded back in. Other mods run on their own threads and carry on.

What debug builds showed on this setup:
- Reading the value at `0x2A50` as a thread pointer crashed.
- The only script thread pointer in the thread local storage block was at `0x2A48`, and it was the mod's own thread.
- After the cleanup call returned, `am_mp_arcade` was still alive. The last log line was the one just before `Cleanup()`'s `WAIT(2000)`.

With the offset corrected, the same cleanup call leaves `am_mp_arcade` marked as killed and the mod's thread running, which supports `TERMINATE_THIS_THREAD()` having ended the mod's thread before. I haven't checked which other game builds use the new offset. 1.3.1 didn't call into the script this way, which matches another user's report on the mod page that 1.3 doesn't hang.

**Fix** (on my fork: https://github.com/blazeblue32/ArcadeSP/tree/clean-fixes, commit https://github.com/blazeblue32/ArcadeSP/commit/0744e43)
Look the offset up at startup: the slot holding the running thread's own pointer, followed by the active flag. The mod refuses to start if it can't identify it. The commit contains only this fix; the branch's other commits are separate.

Tested in game with the same lookup in a debug build: leaving the arcade fades back in outside (two visits in one session). The trimmed build from `clean-fixes` hasn't been tested in game yet.

**Setup**
GTA V Legacy 1.0.3889.0, Script Hook V 3889.0.1158.13, ArcadeSP 1.4. Also running LSPDFR 0.4.9 (RAGE Plugin Hook) and other mods, so this isn't a clean install; I can retest on a clean install if that helps.
