// Lemon 引擎 — OS 用户数据目录解析实现（M7b 批①；ADR-022 D2）
#include "Platform/UserDirs.h"

#include <SDL3/SDL_filesystem.h>

#include <cstdlib>
#include <filesystem>

#include "Core/FileOps.h"
#include "Core/Log.h"

namespace lemon::platform {
namespace fs = std::filesystem;

UserSaveDir ResolveUserSaveDir(const std::string& projectName) {
    UserSaveDir out;
    // name 净化：跨平台非法字符与控制字符替换（'/'、'\'、Windows 保留位）；
    // 净化后空或全点（'.' / '..' / '...'）= 拒收——".." 越层的唯一残余通路
    std::string name;
    name.reserve(projectName.size());
    for (char c : projectName) {
        const unsigned char u = (unsigned char)c;
        if (u < 0x20 || u == 0x7F || c == '/' || c == '\\' || c == ':' || c == '*' ||
            c == '?' || c == '"' || c == '<' || c == '>' || c == '|')
            name += '_';
        else
            name += c;
    }
    bool allDots = !name.empty();
    for (char c : name) allDots = allDots && c == '.';
    if (name.empty() || allDots) {
        LEMON_ERROR("OS 用户目录：非法项目名（空/全点）拒收：'%s'", projectName.c_str());
        return out;
    }

    // 基目录：env 重定向（测试单源）优先 → SDL 平台基目录（win %APPDATA% /
    // mac ~/Library/Application Support；org 传空 = 不加公司段，D2 单段目录）
    std::string dir;
    if (const char* envDir = std::getenv("LEMON_USERDATA_DIR"); envDir && *envDir) {
        dir = (fs::path(envDir) / name).lexically_normal().generic_string();
        std::error_code ec;
        fs::create_directories(dir, ec);
        if (ec) {
            LEMON_ERROR("OS 用户目录不可建（LEMON_USERDATA_DIR=%s）：%s", envDir,
                        dir.c_str());
            return out;
        }
    } else {
        // SDL_GetPrefPath 自建目录并返回尾斜杠路径；无需 SDL_Init（filesystem
        // 族独立，SDL_InitFilesystem 空实现——M7b 批① 核实）
        char* pref = SDL_GetPrefPath(/*org=*/nullptr, name.c_str());
        if (!pref) {
            LEMON_ERROR("OS 用户目录解析失败（SDL_GetPrefPath）：%s", SDL_GetError());
            return out;
        }
        dir = pref;
        SDL_free(pref);
        while (!dir.empty() && dir.back() == '/') dir.pop_back();
    }

    // 可写 probe（D2：不可写 = 红字退出不回退——写侧失败静默是便携式时代的老
    // 路径，安装形态必须当场响亮）：.tmp 写入 + rename 同 SaveStore 落盘链
    const std::string probe = dir + "/.write-probe";
    const char one = 'x';
    if (!lemon::WriteFileAtomic(probe, &one, 1)) {
        LEMON_ERROR("OS 用户目录不可写（存档无处落——D2 不回退安装目录）：%s", dir.c_str());
        return out;
    }
    std::error_code ec;
    fs::remove(fs::path(probe), ec);
    out.ok = true;
    out.path = dir;
    return out;
}

} // namespace lemon::platform
