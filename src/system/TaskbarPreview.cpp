#include "system/TaskbarPreview.h"

#include <windows.h>
#include <shobjidl.h>

bool TaskbarPreview::showWholeWindow(quintptr window)
{
    ITaskbarList3 *taskbar = nullptr;
    if (FAILED(CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&taskbar))))
        return false;
    const bool done = SUCCEEDED(taskbar->HrInit())
        && SUCCEEDED(taskbar->SetThumbnailClip(reinterpret_cast<HWND>(window), nullptr));
    taskbar->Release();
    return done;
}
