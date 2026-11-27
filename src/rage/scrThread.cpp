#include "scrThread.hpp"
#include "Memory.hpp"
#include "atArray.hpp"

namespace rage
{
    scrThread*& scrThread::GetCurrentThread()
    {
        return *reinterpret_cast<scrThread**>(*reinterpret_cast<uintptr_t*>(__readgsqword(0x58)) + (g_IsEnhanced ? 0x7A0 : 0x2A50));
    }

    void scrThread::SetCurrentThreadActive(bool active)
    {
        *reinterpret_cast<bool*>(*reinterpret_cast<uintptr_t*>(__readgsqword(0x58)) + (g_IsEnhanced ? 0x7A8 : 0x2A58)) = active;
    }

    scrThread* scrThread::GetThread(uint32_t hash)
    {
        static bool init = [] {
            if (g_IsEnhanced)
            {
                if (auto addr = Memory::ScanPattern("48 8B 05 ? ? ? ? 48 89 34 F8 48 FF C7 48 39 FB 75 97"))
                    m_Threads = addr->Add(3).Rip().As<decltype(m_Threads)>();
            }
            else
            {
                if (auto addr = Memory::ScanPattern("45 33 F6 8B E9 85 C9 B8")) // Works since b323
                    m_Threads = addr->Sub(4).Rip().Sub(8).As<decltype(m_Threads)>();
            }

            return true;
        }();

        if (!m_Threads)
            return nullptr;

        for (auto& thread : *m_Threads)
        {
            if (thread && *thread->Context()->Id() && *thread->ScriptHash() == hash)
                return thread;
        }

        return nullptr;
    }

    bool scrThread::IsListed(const scrThread* thread)
    {
        if (!thread || !m_Threads)
            return false;

        for (auto& listed : *m_Threads)
        {
            if (listed == thread)
                return true;
        }

        return false;
    }

    // Reads memory that may not be mapped, without crashing.
    static bool SafeRead(const void* address, void* out, size_t size)
    {
        SIZE_T read = 0;
        return ReadProcessMemory(GetCurrentProcess(), address, out, size, &read) && read == size;
    }

    void scrThread::LogThreadLocalStorage(uint32_t currentThreadId)
    {
        GetThread(0); // finds the thread list
        if (!m_Threads)
        {
            LOG("Thread storage probe: script thread list not found.");
            return;
        }

        auto exe = reinterpret_cast<uint8_t*>(GetModuleHandleA(nullptr));
        auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(exe + reinterpret_cast<IMAGE_DOS_HEADER*>(exe)->e_lfanew);
        const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_TLS];

        IMAGE_TLS_DIRECTORY64 tls{};
        DWORD exeIndex = 0;
        if (!dir.VirtualAddress || !SafeRead(exe + dir.VirtualAddress, &tls, sizeof(tls)) || !SafeRead(reinterpret_cast<void*>(tls.AddressOfIndex), &exeIndex, sizeof(exeIndex)))
        {
            LOG("Thread storage probe: could not read the game's TLS directory.");
            return;
        }

        const size_t blockSize = tls.EndAddressOfRawData - tls.StartAddressOfRawData + tls.SizeOfZeroFill;
        const size_t modOffset = g_IsEnhanced ? 0x7A0 : 0x2A50;

        LOGF("Thread storage probe: game TLS index %lu (the mod uses 0), block size 0x%zX, mod uses offset 0x%zX, this thread's id %u.", exeIndex, blockSize, modOffset, currentThreadId);

        auto blocks = reinterpret_cast<uint8_t**>(__readgsqword(0x58));

        std::vector<DWORD> indices{0};
        if (exeIndex != 0)
            indices.push_back(exeIndex);

        for (DWORD index : indices)
        {
            uint8_t* block = nullptr;
            if (!SafeRead(blocks + index, &block, sizeof(block)) || !block)
            {
                LOGF("Thread storage probe: no TLS block for index %lu.", index);
                continue;
            }

            uint64_t value = 0;
            uint8_t flag = 0;
            const bool readable = SafeRead(block + modOffset, &value, sizeof(value)) && SafeRead(block + modOffset + 8, &flag, sizeof(flag));
            LOGF("Thread storage probe: index %lu, readable %d, value at the mod's offset 0x%llX, next byte %u.", index, readable, value, flag);

            int matches = 0;
            for (size_t offset = 0; offset + sizeof(uint64_t) <= blockSize; offset += sizeof(uint64_t))
            {
                scrThread* candidate = nullptr;
                if (!SafeRead(block + offset, &candidate, sizeof(candidate)) || !IsListed(candidate))
                    continue;

                uint8_t next = 0;
                SafeRead(block + offset + 8, &next, sizeof(next));

                const uint32_t id = *candidate->Context()->Id();
                LOGF("Thread storage probe: index %lu, offset 0x%zX holds thread '%.63s' (id %u%s), next byte %u.", index, offset, candidate->ScriptName(), id, id == currentThreadId ? ", THIS THREAD" : "", next);
                matches++;
            }

            LOGF("Thread storage probe: index %lu has %d script thread pointers.", index, matches);
        }
    }
}