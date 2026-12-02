#pragma once

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstddef>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace darkcraft::recording::detail {

struct Handle {
    HANDLE value = nullptr;

    Handle() = default;
    explicit Handle(HANDLE handle) : value(handle) {}
    ~Handle() { reset(); }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    bool valid() const { return value && value != INVALID_HANDLE_VALUE; }
    void reset(HANDLE handle = nullptr) {
        if (valid()) CloseHandle(value);
        value = handle;
    }
};

class Process {
public:
    Process() = default;
    ~Process();
    Process(const Process&) = delete;
    Process& operator=(const Process&) = delete;

    void launch(const std::filesystem::path& executable, const std::vector<std::wstring>& args,
                const std::filesystem::path& log, bool pipeInput);
    void write(std::span<const std::byte> bytes);
    void checkRunning();
    void finish();

private:
    [[noreturn]] void fail(const std::string& reason) const;
    Handle process_;
    Handle pipe_;
    Handle event_;
    std::filesystem::path log_;
};

} // namespace darkcraft::recording::detail
