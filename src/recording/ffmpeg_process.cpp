#include "ffmpeg_process.hpp"

#include <array>
#include <fstream>
#include <random>
#include <stdexcept>

namespace darkcraft::recording::detail {
namespace {

std::wstring quote(const std::wstring& argument) {
    std::wstring result = L"\"";
    std::size_t slashes = 0;
    for (const auto ch : argument) {
        if (ch == L'\\') {
            ++slashes;
            continue;
        }
        result.append(ch == L'"' ? slashes * 2 + 1 : slashes, L'\\');
        result.push_back(ch);
        slashes = 0;
    }
    result.append(slashes * 2, L'\\');
    result.push_back(L'"');
    return result;
}

struct HandleList {
    SIZE_T size = 0;
    std::vector<std::byte> memory;
    LPPROC_THREAD_ATTRIBUTE_LIST value = nullptr;

    HandleList() {
        InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
        memory.resize(size);
        auto* list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(memory.data());
        if (!InitializeProcThreadAttributeList(list, 1, 0, &size))
            throw std::runtime_error("Cannot initialize FFmpeg process attributes");
        value = list;
    }

    ~HandleList() { DeleteProcThreadAttributeList(value); }
};

} // namespace

Process::~Process() {
    pipe_.reset();
    if (process_.valid() && WaitForSingleObject(process_.value, 0) == WAIT_TIMEOUT) {
        TerminateProcess(process_.value, 1);
        WaitForSingleObject(process_.value, 5000);
    }
}

void Process::launch(const std::filesystem::path& executable, const std::vector<std::wstring>& args,
                     const std::filesystem::path& log, bool pipeInput) {
    log_ = log;
    SECURITY_ATTRIBUTES inherit{sizeof(inherit), nullptr, TRUE};
    Handle input;
    if (pipeInput) {
        std::random_device random;
        const auto name = L"\\\\.\\pipe\\DarkCraft-recording-" + std::to_wstring(GetCurrentProcessId())
                        + L"-" + std::to_wstring(random()) + L"-" + std::to_wstring(random())
                        + L"-" + std::to_wstring(random());
        pipe_.reset(CreateNamedPipeW(name.c_str(),
            PIPE_ACCESS_OUTBOUND | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
            PIPE_TYPE_BYTE | PIPE_REJECT_REMOTE_CLIENTS, 1, 65536, 0, 0, nullptr));
        event_.reset(CreateEventW(nullptr, TRUE, FALSE, nullptr));
        if (!pipe_.valid() || !event_.valid()) fail("Cannot create FFmpeg input pipe");
        input.reset(CreateFileW(name.c_str(), GENERIC_READ, 0, &inherit, OPEN_EXISTING, 0, nullptr));
        if (!input.valid()) fail("Cannot open FFmpeg input pipe");
        OVERLAPPED connect{};
        connect.hEvent = event_.value;
        if (!ConnectNamedPipe(pipe_.value, &connect) && GetLastError() != ERROR_PIPE_CONNECTED)
            fail("Cannot connect FFmpeg input pipe");
    } else {
        input.reset(CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                &inherit, OPEN_EXISTING, 0, nullptr));
    }
    Handle output(CreateFileW(log.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              &inherit, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (!input.valid() || !output.valid()) fail("Cannot open FFmpeg process streams");

    std::array handles{input.value, output.value};
    HandleList attributes;
    if (!UpdateProcThreadAttribute(attributes.value, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                   handles.data(), sizeof(handles), nullptr, nullptr))
        fail("Cannot restrict FFmpeg handle inheritance");
    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof(startup);
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdInput = input.value;
    startup.StartupInfo.hStdOutput = output.value;
    startup.StartupInfo.hStdError = output.value;
    startup.lpAttributeList = attributes.value;

    std::wstring command = quote(executable.native());
    for (const auto& arg : args) command += L" " + quote(arg);
    PROCESS_INFORMATION child{};
    if (!CreateProcessW(executable.c_str(), command.data(), nullptr, nullptr, TRUE,
                        CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, nullptr, nullptr,
                        &startup.StartupInfo, &child))
        fail("Cannot launch FFmpeg (Windows error " + std::to_string(GetLastError()) + ")");
    process_.reset(child.hProcess);
    Handle thread(child.hThread);
}

void Process::write(std::span<const std::byte> bytes) {
    while (!bytes.empty()) {
        OVERLAPPED operation{};
        operation.hEvent = event_.value;
        ResetEvent(event_.value);
        DWORD count = 0;
        if (!WriteFile(pipe_.value, bytes.data(), static_cast<DWORD>(bytes.size()), &count, &operation)) {
            if (GetLastError() != ERROR_IO_PENDING) fail("FFmpeg closed the video pipe");
            if (WaitForSingleObject(event_.value, 15000) != WAIT_OBJECT_0) {
                CancelIoEx(pipe_.value, &operation);
                GetOverlappedResult(pipe_.value, &operation, &count, TRUE);
                fail("FFmpeg video input stalled");
            }
            if (!GetOverlappedResult(pipe_.value, &operation, &count, FALSE))
                fail("FFmpeg closed the video pipe");
        }
        if (!count) fail("FFmpeg accepted no video bytes");
        bytes = bytes.subspan(count);
    }
}

void Process::checkRunning() {
    if (WaitForSingleObject(process_.value, 0) != WAIT_TIMEOUT)
        fail("FFmpeg exited during recording");
}

void Process::finish() {
    pipe_.reset();
    const DWORD result = WaitForSingleObject(process_.value, 120000);
    if (result != WAIT_OBJECT_0) fail("FFmpeg finalization did not complete");
    DWORD code{};
    if (!GetExitCodeProcess(process_.value, &code) || code)
        fail("FFmpeg failed (exit " + std::to_string(code) + ")");
}

void Process::fail(const std::string& reason) const {
    std::ifstream file(log_, std::ios::binary | std::ios::ate);
    std::string diagnostic;
    if (file) {
        const auto length = static_cast<std::streamoff>(file.tellg());
        file.seekg(length > 2048 ? length - 2048 : 0);
        std::array<char, 2048> buffer{};
        file.read(buffer.data(), buffer.size());
        diagnostic.assign(buffer.data(), static_cast<std::size_t>(file.gcount()));
    }
    throw std::runtime_error(diagnostic.empty() ? reason : reason + "\n" + diagnostic);
}

} // namespace darkcraft::recording::detail
