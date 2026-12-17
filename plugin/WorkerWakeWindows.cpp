#include "WorkerWake.h"
#include <windows.h>
#include <system_error>

// One consumer per event. Windows retains a pending signal and resets it
// when a waiter consumes it. The audio thread never acquires a worker mutex.
WorkerWake::WorkerWake() : event(CreateEventW(nullptr, FALSE, FALSE, nullptr)) {
    if (!event)
        throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), "CreateEventW");
}
WorkerWake::~WorkerWake() { CloseHandle(event); }
void WorkerWake::signal() noexcept { SetEvent(event); }
void WorkerWake::wait(int milliseconds) noexcept {
    WaitForSingleObject(event, milliseconds < 0 ? INFINITE : static_cast<DWORD>(milliseconds));
}
