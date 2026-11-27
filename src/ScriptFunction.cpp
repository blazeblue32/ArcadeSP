#include "ScriptFunction.hpp"
#include "Memory.hpp"
#include "ScriptData.hpp"
#include "rage/scrProgram.hpp"
#include "rage/scrThread.hpp"
#include "rage/scrValue.hpp"

rage::scrThreadState (*g_RunScriptThread)(rage::scrValue* stack, rage::scrValue** globals, rage::scrProgram* program, rage::scrThreadContext* context) = nullptr;
rage::scrValue** g_ScriptGlobals = nullptr;

// Debug logging for the exit hang. ArcadeSP calls into am_mp_arcade many times per frame, so only
// the first call of each function per visit and anything unusual is logged.
constexpr uint64_t SLOW_CALL_MS = 100;
constexpr uint64_t YIELD_LOG_INTERVAL_MS = 2000;
constexpr int MAX_LOGS_PER_FUNCTION = 5;

struct CallTrace
{
    bool Called = false;
    int YieldingCalls = 0;
    int StateChanges = 0;
};

std::map<uint32_t, CallTrace> g_CallTraces;

static const char* FunctionName(uint32_t pc)
{
    const auto& func = g_ScriptData.Func.AmMpArcade;
    const std::pair<int, const char*> names[] = {
        {func.Init, "Init"},
        {func.Cleanup, "Cleanup"},
        {func.LaunchACM, "LaunchACM"},
        {func.MaintainControls, "MaintainControls"},
        {func.MaintainAudio, "MaintainAudio"},
        {func.MaintainTimecycle, "MaintainTimecycle"},
        {func.MaintainPeds, "MaintainPeds"},
        {func.MaintainJukebox, "MaintainJukebox"},
        {func.MaintainSeating, "MaintainSeating"},
        {func.MaintainFortuneTellerCreation, "MaintainFortuneTellerCreation"},
        {func.MaintainLaptops, "MaintainLaptops"},
        {func.MaintainChairs, "MaintainChairs"},
        {func.MaintainTrophies, "MaintainTrophies"},
        {func.MaintainScriptEvents, "MaintainScriptEvents"},
        {func.MaintainHighScoreScreens, "MaintainHighScoreScreens"},
        {func.MaintainBar, "MaintainBar"},
        {func.MaintainBartender, "MaintainBartender"},
    };

    for (const auto& [address, name] : names)
    {
        if (static_cast<uint32_t>(address) == pc)
            return name;
    }

    return "unknown";
}

void ScriptFunction::ResetTrace()
{
    g_CallTraces.clear();
}

std::string ScriptFunction::DescribeThread(rage::scrThread* thread)
{
    if (!thread)
        return "none";

    // The "current thread" slot can hold something that isn't a thread, so check before reading it.
    char buffer[128];
    if (rage::scrThread::IsListed(thread))
        snprintf(buffer, sizeof(buffer), "%.63s (id %u, state %u)", thread->ScriptName(), *thread->Context()->Id(), static_cast<uint32_t>(*thread->Context()->State()));
    else
        snprintf(buffer, sizeof(buffer), "not a script thread (value %p)", static_cast<void*>(thread));

    return buffer;
}

bool ScriptFunction::CallImpl(rage::scrThread* thread, rage::scrProgram* program, uint32_t pc, const std::vector<uint64_t>& args, void* returnValue, uint32_t returnSize, uint32_t timeoutMs)
{
    static bool init = [] {
        if (g_IsEnhanced)
        {
            if (auto addr = Memory::ScanPattern("49 63 41 1C"))
                g_RunScriptThread = addr->Sub(0x24).As<decltype(g_RunScriptThread)>();

            if (auto addr = Memory::ScanPattern("48 8B 8E B8 00 00 00 48 8D 15 ? ? ? ? 49 89 D8"))
                g_ScriptGlobals = addr->Add(7).Add(3).Rip().As<decltype(g_ScriptGlobals)>();
        }
        else
        {
            if (auto addr = Memory::ScanPattern("E8 ? ? ? ? 48 85 FF 48 89 1D"))
                g_RunScriptThread = addr->Add(1).Rip().As<decltype(g_RunScriptThread)>();

            if (auto addr = Memory::ScanPattern("48 8D 15 ? ? ? ? 4C 8B C0 E8 ? ? ? ? 48 85 FF 48 89 1D"))
                g_ScriptGlobals = addr->Add(3).Rip().As<decltype(g_ScriptGlobals)>();
        }

        return true;
    }();

    if (!g_RunScriptThread || !g_ScriptGlobals)
        return false;

    if (!thread || !program || !pc)
        return false;

    auto& curThread = rage::scrThread::GetCurrentThread(); // don't use a copy here
    auto ogThread = curThread;
    auto ogState = *thread->Context()->State();

    // ogThread should be the thread this mod itself runs on (created by Script Hook V).
    const bool hostKnown = rage::scrThread::IsListed(ogThread);
    const uint32_t hostId = hostKnown ? *ogThread->Context()->Id() : 0;
    const auto hostState = hostKnown ? *ogThread->Context()->State() : rage::scrThreadState::KILLED;

    const char* name = FunctionName(pc);
    auto& trace = g_CallTraces[pc];
    const bool firstCall = !trace.Called;
    trace.Called = true;

    if (firstCall)
        LOGF("%s: first call this visit. Host thread: %s. Target thread: %s.", name, DescribeThread(ogThread).c_str(), DescribeThread(thread).c_str());

    curThread = thread;
    rage::scrThread::SetCurrentThreadActive(true);

    alignas(4) uint8_t ctxStorage[0xB0]; // we must use a copy
    std::memcpy(ctxStorage, thread->Context(), g_IsEnhanced ? 0xB0 : 0xA8);

    auto ctx = reinterpret_cast<rage::scrThreadContext*>(ctxStorage);
    auto stack = thread->Stack();
    auto topStack = *ctx->StackPointer();

    for (auto& arg : args)
        stack[(*ctx->StackPointer())++].Any = arg;

    stack[(*ctx->StackPointer())++].Any = 0;
    *ctx->ProgramCounter() = pc;
    *ctx->State() = rage::scrThreadState::RUNNING;

    bool completed = true;
    const auto startTime = GetTickCount64();
    int yields = 0;
    bool logYields = false;
    uint64_t lastYieldLog = 0;
    auto result = g_RunScriptThread(stack, g_ScriptGlobals, program, ctx);
    while (result == rage::scrThreadState::IDLE)
    {
        // A yielding function can wait forever on something that never happens in SP
        // (e.g. am_mp_arcade's cleanup), so callers can choose to give up after a while.
        if (timeoutMs && GetTickCount64() - startTime >= timeoutMs)
        {
            completed = false;
            break;
        }

        const auto now = GetTickCount64();
        bool logThisYield = false;
        if (yields++ == 0)
            logThisYield = logYields = trace.YieldingCalls++ < MAX_LOGS_PER_FUNCTION;
        else
            logThisYield = now - lastYieldLog >= YIELD_LOG_INTERVAL_MS;

        if (logThisYield || (yields == 1 && !logYields))
            lastYieldLog = now;

        if (logThisYield)
            LOGF("%s: yielded (yield %d, %llu ms so far, wait timer %f). Current thread: %s.", name, yields, now - startTime, *ctx->WaitTimer(), DescribeThread(curThread).c_str());

        WAIT(static_cast<DWORD>(*ctx->WaitTimer() * 1000.0f)); // for yielding functions (e.g., calling WAIT)

        if (logThisYield)
            LOGF("%s: resumed. Current thread: %s.", name, DescribeThread(curThread).c_str());

        result = g_RunScriptThread(stack, g_ScriptGlobals, program, ctx);
    }

    const auto elapsed = GetTickCount64() - startTime;
    const bool currentChanged = yields == 0 && curThread != thread;
    const bool targetChanged = *thread->Context()->State() != ogState;
    const std::string currentAfter = DescribeThread(curThread);
    const std::string targetAfter = DescribeThread(thread);

    curThread = ogThread;
    rage::scrThread::SetCurrentThreadActive(ogThread != nullptr);

    // If the called script function uses a START_NEW_SCRIPT_* native,
    // StartNewScriptInternal sets the current thread state to RUNNING.
    // Since we spoof the current thread, this ends up modifying our target
    // thread's state. This is a problem when the thread was meant to stay
    // paused while we call specific functions in it, so we restore the original
    // state if it was changed during the call. KILLED is not restored on purpose,
    // if the script decided to terminate itself (e.g. via cleanup), we let it die.
    if (*thread->Context()->State() != ogState && *thread->Context()->State() != rage::scrThreadState::KILLED)
        *thread->Context()->State() = ogState;

    const bool hostChanged = hostKnown && (*ogThread->Context()->Id() != hostId || *ogThread->Context()->State() != hostState);
    if (hostChanged)
        LOGF("%s: HOST THREAD CHANGED during the call: id %u -> %u, state %u -> %u.", name, hostId, *ogThread->Context()->Id(), static_cast<uint32_t>(hostState), static_cast<uint32_t>(*ogThread->Context()->State()));

    const bool logStateChange = (targetChanged || currentChanged) && trace.StateChanges++ < MAX_LOGS_PER_FUNCTION;
    if (firstCall || hostChanged || logStateChange || logYields || elapsed >= SLOW_CALL_MS)
        LOGF("%s: returned (completed %d, VM result %u, %llu ms, %d yields). Before restoring, current thread: %s, target thread: %s.", name, completed, static_cast<uint32_t>(result), elapsed, yields, currentAfter.c_str(), targetAfter.c_str());

    if (returnValue && completed)
        std::memcpy(returnValue, stack + topStack, returnSize);

    return completed;
}