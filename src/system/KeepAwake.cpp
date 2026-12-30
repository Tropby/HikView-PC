#include "system/KeepAwake.h"

#include <windows.h>

void KeepAwake::set(bool on)
{
    if (on == m_on)
        return;
    m_on = on;
    SetThreadExecutionState(on ? ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED
                               : ES_CONTINUOUS);
}
