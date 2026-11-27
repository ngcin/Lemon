// Lemon 编辑器 — 在系统文件管理器中显示（接口见 Reveal.h）
#include "Tooling/Reveal.h"

#include <filesystem>
#include <thread>
#include <vector>

#include <SDL3/SDL_process.h>
#include <SDL3/SDL_stdinc.h>

#include "Core/Log.h"

namespace lemon::editor {

bool RevealInFileManager(const std::string& absPath) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (absPath.empty() || !fs::exists(fs::path(absPath), ec)) return false;

    std::vector<std::string> store;
    store.reserve(8); // 先留足：argv 存的是元素内部 c_str()，扩容搬运会让短串（SSO）指针悬空
    const auto arg = [&store](std::string a) {
        store.push_back(std::move(a));
        return store.back().c_str();
    };
    std::vector<const char*> argv;
#if defined(_WIN32)
    argv.push_back(arg("explorer"));
    argv.push_back(arg("/select,"));
    argv.push_back(arg(absPath));
#elif defined(__APPLE__)
    argv.push_back(arg("/usr/bin/open"));
    argv.push_back(arg("-R"));
    argv.push_back(arg(absPath));
#else
    argv.push_back(arg("xdg-open"));
    std::string dir = absPath;
    if (!fs::is_directory(fs::path(dir), ec))
        if (const size_t s = dir.find_last_of("/\\"); s != std::string::npos) dir.resize(s);
    argv.push_back(arg(dir));
#endif
    argv.push_back(nullptr);

    SDL_Process* proc = SDL_CreateProcess(argv.data(), /*pipe_stdio=*/false);
    if (!proc) {
        LEMON_WARN("在文件管理器中显示失败（无法启动 %s）：%s", argv[0], SDL_GetError());
        return false;
    }
    std::thread([proc] { // 即起即弃：等子进程退出并回收句柄
        SDL_WaitProcess(proc, true, nullptr);
        SDL_DestroyProcess(proc);
    }).detach();
    return true;
}

} // namespace lemon::editor
