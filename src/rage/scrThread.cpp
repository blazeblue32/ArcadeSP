#include "scrThread.hpp"
#include "Memory.hpp"
#include "atArray.hpp"

namespace rage
{
    // Offset of the current script thread pointer in the game's thread local storage. The "thread
    // active" flag follows it. It moves between game builds, so FindCurrentThreadSlot looks it up.
    static size_t g_CurrentThreadOffset = 0;

    scrThread*& scrThread::GetCurrentThread()
    {
        return *reinterpret_cast<scrThread**>(*reinterpret_cast<uintptr_t*>(__readgsqword(0x58)) + g_CurrentThreadOffset);
    }

    void scrThread::SetCurrentThreadActive(bool active)
    {
        *reinterpret_cast<bool*>(*reinterpret_cast<uintptr_t*>(__readgsqword(0x58)) + g_CurrentThreadOffset + sizeof(scrThread*)) = active;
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

    bool scrThread::FindCurrentThreadSlot(uint32_t currentThreadId)
    {
        GetThread(0); // finds the thread list
        if (!m_Threads)
        {
            LOG("Script thread list not found.");
            return false;
        }

        // The size of the game's thread local storage block, from its TLS directory.
        auto exe = reinterpret_cast<uint8_t*>(GetModuleHandleA(nullptr));
        auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(exe + reinterpret_cast<IMAGE_DOS_HEADER*>(exe)->e_lfanew);
        const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_TLS];
        if (!dir.VirtualAddress)
        {
            LOG("The game has no TLS directory.");
            return false;
        }

        auto tls = reinterpret_cast<IMAGE_TLS_DIRECTORY64*>(exe + dir.VirtualAddress);
        if (*reinterpret_cast<DWORD*>(tls->AddressOfIndex) != 0)
        {
            LOG("The game's TLS index is not 0, which this mod assumes.");
            return false;
        }

        const size_t blockSize = tls->EndAddressOfRawData - tls->StartAddressOfRawData + tls->SizeOfZeroFill;
        auto block = *reinterpret_cast<uint8_t**>(__readgsqword(0x58));

        // We are running on a script thread right now, so the slot is the one holding a pointer to
        // the thread with our id, followed by a set "active" flag.
        const size_t usualOffset = g_IsEnhanced ? 0x7A0 : 0x2A50;
        size_t found = 0;
        int matches = 0;

        for (size_t offset = 0; offset + sizeof(scrThread*) < blockSize; offset += sizeof(scrThread*))
        {
            auto candidate = *reinterpret_cast<scrThread**>(block + offset);
            if (!IsListed(candidate) || *candidate->Context()->Id() != currentThreadId || block[offset + sizeof(scrThread*)] != 1)
                continue;

            LOGF("Current script thread candidate at TLS offset 0x%zX.", offset);
            if (found != usualOffset)
                found = offset;
            matches++;
        }

        if (matches == 0 || (matches > 1 && found != usualOffset))
        {
            LOGF("Could not tell where the current script thread is stored (%d candidates).", matches);
            return false;
        }

        g_CurrentThreadOffset = found;
        LOGF("Using TLS offset 0x%zX for the current script thread (usually 0x%zX).", found, usualOffset);
        return true;
    }
}