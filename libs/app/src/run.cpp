#include "application_state.hpp"

#include <atomic>
#include <cstdio>
#include <cstdlib>

#if defined(_WIN32)
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <semaphore.h>
#include <unistd.h>
#endif

namespace jumper {
namespace detail {
namespace {

// The requests to stop. The first one ends the wait below, and the second one ends the process at once.
std::atomic<int> requests{0};

#if defined(_WIN32)
HANDLE asked = nullptr;
BOOL WINAPI on_request(DWORD kind) {
    if (kind != CTRL_C_EVENT && kind != CTRL_BREAK_EVENT && kind != CTRL_CLOSE_EVENT && kind != CTRL_SHUTDOWN_EVENT) return FALSE;
    if (requests.fetch_add(1) != 0) TerminateProcess(GetCurrentProcess(), 1);
    SetEvent(asked);
    if (kind == CTRL_CLOSE_EVENT || kind == CTRL_SHUTDOWN_EVENT) Sleep(INFINITE); // The process ends when this returns.
    return TRUE;
}
void listen_for_requests() {
    if (asked == nullptr) asked = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    ResetEvent(asked);
    SetConsoleCtrlHandler(on_request, TRUE);
}
void wait_for_request() { WaitForSingleObject(asked, INFINITE); }
#else
sem_t asked;
void on_request(int) { // Only what a signal handler may call.
    const int before = errno;
    if (requests.fetch_add(1) != 0) _exit(1);
    sem_post(&asked);
    errno = before;
}
void listen_for_requests() {
    sem_init(&asked, 0, 0);
    struct sigaction action {};
    action.sa_handler = on_request;
    action.sa_flags = SA_RESTART;
    sigemptyset(&action.sa_mask);
    sigaction(SIGTERM, &action, nullptr);
    sigaction(SIGINT, &action, nullptr);
}
void wait_for_request() {
    while (sem_wait(&asked) != 0) {}
}
#endif

void print(const Error& error) {
    const std::string report = error.report() + "\n";
    std::fwrite(report.data(), 1, report.size(), stderr);
    std::fflush(stderr);
}
// The end of a program that could not let go of everything: a thread that is stuck may still use static objects.
[[noreturn]] void end_at_once(application_state& state, const Error& error) {
    print(error);
    state.logs.writer.flush(std::chrono::seconds{1});
    std::_Exit(1);
}

// `run` is no friend of `Application`, and the constructor for a list that is made while the program runs is private.
// So the application is made without a list and gets it here. See thin-slice.md, header faults.
application_state& through_the_door(const Application& app);
template <auto Member> struct application_door {
    friend application_state& through_the_door(const Application& app) { return *(app.*Member); }
};

} // namespace
} // namespace detail

template struct detail::application_door<&Application::state_>;

int detail::run(int argc, const char* const* argv, std::initializer_list<listed> list) {
    requests = 0;
    listen_for_requests();
    if (argc > 1) {
        const std::string_view first = argv[1];
        for (const std::string_view question : {"--jumper-check", "--jumper-graph", "--jumper-conditions", "--jumper-schema", "--jumper-config"}) {
            if (first != question) continue;
            std::fprintf(stderr, "%s is not in the thin slice.\n", argv[1]);
            return 2;
        }
    }
    try {
        Application app(Config::load(argc, argv));
        application_state& state = through_the_door(app);
        state.list = list;
        try {
            app.start();
        } catch (const StartupFailed& failure) {
            for (const Fault& fault : failure.faults())
                if (fault.code == codes::stop_incomplete) end_at_once(state, failure);
            print(failure);
            return 1;
        }
        wait_for_request();
        try {
            app.stop();
        } catch (const Error& failure) { end_at_once(state, failure); }
        return 0;
    } catch (const Error& failure) { print(failure); } catch (const std::exception& failure) {
        std::fprintf(stderr, "%s\n", failure.what());
    }
    return 1;
}

} // namespace jumper
