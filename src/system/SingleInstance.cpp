#include "system/SingleInstance.h"

#include <windows.h>

namespace {

HANDLE runningAnswer = nullptr;

} // namespace

SingleInstance::SingleInstance(const QString &name)
{
    // "Local" is one login to Windows, so other users are not affected.
    const std::wstring base = (QStringLiteral("Local\\") + name).toStdWString();
    m_mutex = CreateMutexW(nullptr, FALSE, base.c_str());
    m_answer = CreateEventW(nullptr, FALSE, FALSE, (base + L" shown").c_str());
}

SingleInstance::~SingleInstance()
{
    if (m_owner) {
        runningAnswer = nullptr;
        ReleaseMutex(m_mutex);
    }
    if (m_mutex)
        CloseHandle(m_mutex);
    if (m_answer)
        CloseHandle(m_answer);
}

unsigned SingleInstance::request()
{
    static const UINT message = RegisterWindowMessageW(L"HikView-PC show window");
    return message;
}

void SingleInstance::answer()
{
    if (runningAnswer)
        SetEvent(runningAnswer);
}

bool SingleInstance::start(int patience)
{
    if (!m_mutex || !m_answer)
        return true; // better twice than not at all
    const auto isMine = [](DWORD result) {
        return result == WAIT_OBJECT_0 || result == WAIT_ABANDONED_0; // abandoned: it crashed
    };
    DWORD result = WaitForSingleObject(m_mutex, 0);
    if (!isMine(result)) {
        ResetEvent(m_answer);
        // Windows lets only the program in front bring another one there.
        AllowSetForegroundWindow(ASFW_ANY);
        PostMessageW(HWND_BROADCAST, request(), 0, 0);
        const HANDLE handles[] = {m_mutex, m_answer};
        result = WaitForMultipleObjects(2, handles, FALSE, DWORD(patience));
    }
    m_owner = isMine(result);
    if (m_owner)
        runningAnswer = m_answer;
    return m_owner;
}
