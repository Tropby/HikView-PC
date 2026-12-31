#pragma once

#include <QtTypes>

// libVLC limits the preview in the taskbar to the picture it has opened or resized last.
namespace TaskbarPreview {

// Shows the whole window again. The calling thread needs COM, as Qt's main thread has it.
bool showWholeWindow(quintptr window);

} // namespace TaskbarPreview
