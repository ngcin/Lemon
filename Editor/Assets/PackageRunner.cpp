// Lemon 编辑器 — Windows 包编排 runner 实现（S2 批②；见 PackageRunner.h 头注）
// 跨平台面：lemon-editor-core 进 win 构建（批⑤ 实证 VM 全目标含 Editor）——
// 进程探活/终止按平台分派（POSIX kill/pkill；Win32 OpenProcess/taskkill /T /F）。
#include "Assets/PackageRunner.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>

#ifdef _WIN32
#include <windows.h>
#else
#include <errno.h>
#include <signal.h>
#include <unistd.h>
#endif

namespace lemon::editor {
namespace {

constexpr size_t kCapacity = 1024; // 行环上限（超出丢最旧——EditorLogRing 口径轻量版）

/// 单引号包裹转义（shell 元字符安全——ProjectWizard::BuildDotnetCommand 同关切；
/// 单引号串内唯一活口 = 单引号本身，'\'' 关-填-开）。仅 POSIX shell 侧用。
std::string ShellQuote(const std::string& s) {
    std::string out = "'";
    for (char c : s) {
        if (c == '\'') out += "'\\''";
        else out += c;
    }
    out += "'";
    return out;
}

std::string NowStamp() {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%lld", (long long)time(nullptr));
    return buf;
}

/// 进程探活（pid 语义跨平台）
bool ProcessAlive(long pid) {
    if (pid <= 0) return false;
#ifdef _WIN32
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, (DWORD)pid);
    if (!h) return false; // 权限不足/已退出——按已退出判（编排脚本是自己起的子进程）
    DWORD code = 0;
    const bool alive = GetExitCodeProcess(h, &code) && code == STILL_ACTIVE;
    CloseHandle(h);
    return alive;
#else
    return kill((pid_t)pid, 0) == 0 || errno != ESRCH;
#endif
}

/// 进程树终止（编排脚本 + 其后台子 shell；Win taskkill /T = 树杀）
void TerminateTree(long pid, const std::string& runDir) {
#ifdef _WIN32
    if (pid > 0) {
        std::string sys = "taskkill /F /T /PID " + std::to_string(pid) + " >nul 2>&1";
        (void)std::system(sys.c_str());
    }
    (void)runDir;
#else
    // pkill -f 命中本运行唯一令牌（run 目录路径）——SIGTERM 脚本及其后台子 shell
    std::string sys = "pkill -TERM -f " + ShellQuote(runDir) + " 2>/dev/null";
    (void)std::system(sys.c_str());
    if (pid > 0) kill((pid_t)pid, SIGTERM);
#endif
}

} // namespace

bool PackageRunner::Start(const Options& opt) {
    if (state_ == State::Running) return false;
    if (opt.outDir.empty()) {
        // 运行目录挂在 outDir 下（空 = 无落点；面板/冒烟侧默认 <root>/.lemon/pkg）
        AppendSysLine("package-runner: outDir 为空——Start 拒绝（调用方补默认值）");
        state_ = State::Done;
        return false;
    }
    lines_.clear();
    pendingLine_.clear();
    resultLine_.clear();
    exitCode_ = -1;

    // 运行目录（.lemon 同款隐藏目录；每次运行独立——历史留档对账；先建目录——
    // shell 重定向 / rc 落盘都依赖它在场）
    runDir_ = opt.outDir + "/.package-run-" + NowStamp();
    std::error_code ec;
    std::filesystem::create_directories(runDir_, ec);
    if (ec) {
        AppendSysLine("package-runner: 运行目录创建失败（" + ec.message() + "）：" + runDir_);
        state_ = State::Done;
        return false;
    }
    logPath_ = runDir_ + "/run.log";
    pidPath_ = runDir_ + "/pid";
    rcPath_ = runDir_ + "/rc";
    logOffset_ = 0;

    std::string forms = opt.zip && opt.nsi ? "zip,nsi" : opt.zip ? "zip" : "nsi";
    std::string cmd = ShellQuote(opt.scriptPath) + " --project " +
                      ShellQuote(opt.projectDir);
    if (!opt.outDir.empty()) cmd += " --out " + ShellQuote(opt.outDir);
    cmd += " --forms " + forms;
    if (opt.dryRun) cmd += " --dry-run";
    // 后台子 shell：脚本退出即落 rc（rc 文件在场 = Done 的唯一事实源）；
    // $! 落 pid 文件（取消/探活锚）
    std::string shell =
        "( " + cmd + " > " + ShellQuote(logPath_) + " 2>&1; echo $? > " +
        ShellQuote(rcPath_) + " ) & echo $! > " + ShellQuote(pidPath_);
    if (std::system(shell.c_str()) != 0) {
        AppendSysLine("package-runner: 启动失败（system rc!=0）：" + shell);
        state_ = State::Done;
        return false;
    }
    state_ = State::Running;
    AppendSysLine(opt.dryRun ? "package-runner: dry-run 启动（" + runDir_ + "）"
                             : "package-runner: 打包启动（" + runDir_ + "）");
    return true;
}

int PackageRunner::Poll() {
    if (state_ != State::Running) return 0;

    int added = 0;
    {
        std::ifstream in(logPath_, std::ios::binary);
        if (in) {
            in.seekg(logOffset_);
            std::string chunk((std::istreambuf_iterator<char>(in)),
                              std::istreambuf_iterator<char>());
            logOffset_ += (long)chunk.size();
            // 行切分（残段跨 Poll 携带——长行/慢写入不丢不重）
            pendingLine_ += chunk;
            size_t pos;
            while ((pos = pendingLine_.find('\n')) != std::string::npos) {
                std::string line = pendingLine_.substr(0, pos);
                pendingLine_.erase(0, pos + 1);
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (!line.empty()) {
                    AppendLine(line);
                    ++added;
                }
            }
        }
    }

    // pid 文件懒读（父 shell 异步落盘；首次 Poll 捕获）
    if (runPid_ <= 0) {
        std::ifstream pf(pidPath_);
        if (pf) {
            std::string v;
            std::getline(pf, v);
            runPid_ = std::atol(v.c_str());
        }
    }

    // rc 收割（在场的唯一事实源；读一次即定终态）
    if (std::ifstream rc(rcPath_); rc) {
        std::string v;
        std::getline(rc, v);
        exitCode_ = std::atoi(v.c_str());
        if (pendingLine_.find_first_not_of(" \t\r") != std::string::npos) {
            AppendLine(pendingLine_); // 尾部无换行残段落账
            ++added;
            pendingLine_.clear();
        }
        state_ = State::Done;
        return added;
    }
    // pid 探活：进程消失且 rc 缺席 = 无结论退出（信号/机器因素）——Done 响亮
    if (runPid_ > 0 && !ProcessAlive(runPid_)) {
        exitCode_ = -1;
        AppendSysLine("package-runner: 进程已退出且无 rc 结论（异常终止？）");
        state_ = State::Done;
    }
    return added;
}

void PackageRunner::Cancel() {
    if (state_ != State::Running) return;
    TerminateTree(runPid_, runDir_);
    state_ = State::Cancelled;
    AppendSysLine("package-runner: 已取消（VM 侧已在跑的段会自然结束，产物路径见共享目录）");
}

void PackageRunner::AppendLine(const std::string& text) {
    if (text.rfind("RESULT package-win", 0) == 0) resultLine_ = text;
    if (lines_.size() >= kCapacity) lines_.erase(lines_.begin());
    lines_.push_back({false, text});
}

std::vector<PackageRunner::Line> PackageRunner::Snapshot() const { return lines_; }

} // namespace lemon::editor
