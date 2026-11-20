// Lemon 编辑器 — Windows 包编排 runner（M7b 段后支持批 S2 批②；S2 批①
// tools/package-win.sh 的编辑器薄壳消费面——打包逻辑零下沉，面板只收集参数）。
//
// 架构 = 文件轮询（非 线程+popen）：脚本 stdout 重定向到运行目录 run.log +
// rc 标记文件，UI 线程每帧 Poll() 增量读。选型理由：VM 冷构建分钟级长任务，
// 轮询无线程生命周期/管道死锁面；取消 = SIGTERM 对 pidfile 真实可达（绕开
// M8.5 批⑭ #34 popen 注入债）；与回归/CI 手动档消费同一条脚本路径（薄壳纪律）。
// 已知边界：本地 kill 不断 VM 侧 schtasks 段（编排脚本语义——正在跑的远程
// 段会自然结束后留下产物），面板取消文案如实说明。
// 平台口径：**运行态仅 mac 宿主**（本链定义——VM 农场链宿主面）；win 侧 =
// 编译面（批⑤ 实证 VM 全目标构建含 lemon-editor-core——进程 API 按平台分派
// 只为编译通过，cmd/sh 启动串未做 win 运行态适配）。
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace lemon::editor {

class PackageRunner {
public:
    enum class State { Idle, Running, Done, Cancelled };
    struct Options {
        std::string scriptPath; // tools/package-win.sh 绝对路径（CMake 注入单源）
        std::string projectDir; // 游戏工程根（绝对；dry-run 亦须）
        std::string outDir;     // 产物目录（绝对；空 = 脚本默认 <project>/.lemon/pkg）
        bool zip = true;
        bool nsi = true;
        bool dryRun = false;    // --dry-run：前置探测 + 计划行，秒级（面板 chips 源）
    };
    /// 启动（后台 shell + 重定向；Running 期间调用 = 丢弃返回 false）。
    /// 运行目录 = <outDir>/.package-run-<秒级时戳>/（run.log / pid / rc）。
    bool Start(const Options& opt);
    /// 每帧驱动：日志增量读 + rc 收割 + pid 探活（Idle/Done 下零成本）。
    /// 返回本次新增完整行数（面板 dirty 提示/自动滚动用）。
    int Poll();
    /// 取消（SIGTERM 脚本子进程树——pkill -f 命中本运行唯一 run 目录令牌；
    /// 终态 Cancelled。VM 侧已 kick 的段自然跑完不中断，见头注边界）。
    void Cancel();
    /// 状态（GetState 命名——成员函数名 State 会遮蔽枚举类型名，C++ 类域查找）
    State GetState() const { return state_; }
    int ExitCode() const { return exitCode_; } // Done 后有效（脚本 rc；-1 = 无结论退出）
    /// RESULT package-win 行原文（面板高亮 + --smoke-package 裁决锚）
    const std::string& ResultLine() const { return resultLine_; }
    struct Line {
        bool err;       // stderr 通道（本脚本 stdout/stderr 合流，恒 false；留扩展）
        std::string text;
    };
    std::vector<Line> Snapshot() const; // UI 帧消费（全量拷贝；容量环 1024 行）
    void ClearLines() { lines_.clear(); }

private:
    void AppendLine(const std::string& text);
    void AppendSysLine(const std::string& text) { lines_.push_back({false, text}); }

    State state_ = State::Idle;
    int exitCode_ = -1;
    std::string runDir_, logPath_, pidPath_, rcPath_;
    long logOffset_ = 0;          // 已消费字节（增量读锚）
    std::string pendingLine_;     // 无换行残段（跨 Poll 携带）
    std::string resultLine_;
    std::vector<Line> lines_;     // 定容截断（>kCapacity 丢最旧——日志环口径）
    long runPid_ = -1;            // 子 shell pid（探活/取消）
};

} // namespace lemon::editor
