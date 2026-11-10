// Lemon 引擎 — 组件注册表（03 文档 §3：反射元数据，Inspector 与序列化共用）
// 设计：
//   * 每个登记组件在 ComponentCatalog.cpp 显式登记（可审计的单一列表，不玩
//     静态 registrar——规避跨编译单元初始化顺序坑）；
//   * 序列化按 name 匹配（.scene 可读可 diff），运行时 Find = metas_ 线性
//     strcmp（现 34 项量级可接受；组件数显著增长或 Find 入每帧路径时再补
//     name→id 索引——#52：原注释宣称的索引从未实现）；
//   * 字段元数据含偏移与类型，codec 按类型遍历读写 POD；范围/控件元数据
//     （编辑器 Inspector 细化）在 M4 扩展，接口预留 flags 位。
#pragma once

#include <cstdint>
#include <cstring> // std::strcmp（MSVC 无 __builtin_*；Windows 阻断项③，07 §3.6）
#include <vector>

#include "Core/Log.h"

namespace lemon::ecs {

enum class FieldType : uint8_t {
    Float,
    Double,
    Int32,
    UInt32,
    UInt64,
    Int16,
    UInt16,
    Int8,
    UInt8,
    Bool,
    Vec2,       // 2×float（lemon::Vec2）
    EntityRef,  // uint64_t Entity 句柄（存档时解析为 id 引用表）
    TeamRef,    // uint32_t Team id
    Blob24,     // char[24]（tag 等定长字符串）
};

struct FieldMeta {
    const char* name;
    FieldType type;
    uint16_t offset;
    uint32_t flags;
};

/// FieldMeta.flags 位：运行时态字段（目标缓存/计时相位等），序列化跳过
static constexpr uint32_t kFieldRuntime = 1u;

// ---- 编辑器元数据（M4.1 内核 #6；独立平行表，不占 FieldMeta.flags——布局探针
// C# 侧只镜像运行时位，编辑器提示留在编辑域。Inspector 按此渲染控件）----
enum class FieldHint : uint32_t {
    None     = 0,
    Degree   = 1u << 0,  // 弧度存储，Inspector 以角度显示/编辑
    ColorHex = 1u << 1,  // UInt32 颜色（ColorEdit 控件）
    Bool8    = 1u << 2,  // UInt8 布尔语义（Checkbox 控件）
    Enum     = 1u << 3,  // 整数枚举（enumNames 名表，值 = 下标）
    AssetRef = 1u << 4,  // 资产引用（GUID 槽控件；M4.4 接通）
    Hide     = 1u << 5,  // 不进 Inspector（池内冗余字段）
    Range    = 1u << 6,  // 数值夹取 [rangeMin, rangeMax]（Drag 控件）
    Reset    = 1u << 7,  // 字段级重置按钮（Inspector 值列尾；恢复默认构造值）
    ClipRef  = 1u << 8,  // clip 资产槽（uint32 = .clip 资产 GUID 低 32 位；M5 批③）
    AnimSetRef    = 1u << 9,  // 动画集槽（uint64 = .ani 集资产 GUID；T3d 批①）
    ControllerRef = 1u << 10, // 状态机槽（uint64 = .controller 资产 GUID；T3d 批①）
    RmlRef        = 1u << 11, // .rml 文档槽（uint64 = 资产 GUID 全量；M6b 批③d 前置）
    AudioRef      = 1u << 12, // 音频资产槽（uint64 = 资产 GUID 全量；M6c 批③）
    PrefabRef     = 1u << 13, // prefab 资产槽（uint32 = prefab GUID 低 32 位；M8.5 批④）
};
inline constexpr FieldHint operator|(FieldHint a, FieldHint b) {
    return (FieldHint)((uint32_t)a | (uint32_t)b);
}
inline constexpr bool HasHint(FieldHint h, FieldHint bit) {
    return ((uint32_t)h & (uint32_t)bit) != 0;
}

struct FieldEditorMeta {
    FieldHint hints = FieldHint::None;
    float rangeMin = 0.0f, rangeMax = 0.0f;
    const char* const* enumNames = nullptr; // Enum：名表（enumCount 项，枚举值 = 下标）
    uint32_t enumCount = 0;
    const char* tooltip = nullptr;          // 悬浮提示（nullptr = 无）
};

/// 定长数组段元数据（StatusEffects.active / Inventory.items / Equipment.relicIds
/// 这类"POD 元素定长数组 + count"字段；M2 特判路径，M5 数组元数据并入字段表后移除）
struct ArraySegMeta {
    const char* comp;      // 所属组件名
    const char* field;     // 序列化键名
    uint16_t offset;       // 数组首元素偏移
    uint16_t elemSize;     // sizeof(元素)
    uint16_t countOffset;  // uint8 count 字段偏移；0xFFFF = 定长（无 count，用 maxCount）
    uint16_t maxCount;     // 容量
    // 元素内字段表（元素内偏移）；nullptr = uint32 标量数组（json 数值数组）
    const FieldMeta* elemFields;
    uint16_t elemFieldCount;
};

struct ComponentMeta {
    const char* name;      // "Transform2D"（序列化键，改名 = 格式变更）
    uint16_t id;           // 登记序（运行时索引）
    uint16_t fieldCount;
    uint32_t sizeOf;
    const FieldMeta* fields;
    const FieldEditorMeta* editorMeta; // 编辑器元数据平行表（与 fields 等长；nullptr = 全默认）
    const ArraySegMeta* arraySeg; // 数组段（无则 nullptr）
    // 运行时构造钩子（SceneArchive 按元数据读写组件，不逐组件手写 codec）
    bool (*hasFn)(class Scene&, Entity);
    void* (*emplaceFn)(class Scene&, Entity);      // 不存在时构造，返回组件指针
    const void* (*readFn)(class Scene&, Entity);   // 只读取址，不存在返回 nullptr
    // 可写取址（存在时返回指针，否则 nullptr；Inspector 编辑/M4.2 Undo 记录用）
    void* (*getFn)(class Scene&, Entity) = nullptr;
    // 全池遍历（StateHash/提取层；C 回调+ctx 避免模板穿透元数据层）
    void (*forEachFn)(class Scene&, void (*)(Entity, const void*, void*), void* ctx);
    // 移除组件（M3 脚本结构命令缓冲用；nullptr = 不支持）
    void (*removeFn)(class Scene&, Entity) = nullptr;
    // 池大小（M3 桥并行切段构造用；nullptr = 不支持）
    uint32_t (*countFn)(class Scene&) = nullptr;
    // 按池序分段遍历 [begin,end)（M3 桥并行构造；nullptr = 不支持）
    void (*forEachRangeFn)(class Scene&, uint32_t, uint32_t,
                           void (*)(Entity, const void*, void*), void*) = nullptr;
    // 默认构造到调用方缓冲（placement-new；Inspector 字段级重置读默认值；
    // nullptr = 不支持。构造口径与 emplaceFn 一致）
    void (*constructFn)(void* mem) = nullptr;
    // 池 dense 实体数组基址（D5 批量帧护栏，M7a 批③；评审 §D5）：ScriptHost gather
    // 期记录、托管 tick 窗口内结构操作后比对——池越容量重分配时基址搬移 = 收集
    // 指针悬垂的精确判据（容量余量内 emplace 不动基址 = 零误伤）。nullptr = 不支持
    //（该组件不参与护栏）。基址仅作比较用，不 deref。
    const void* (*poolDataFn)(class Scene&) = nullptr;
    // 池容量预留（D5 护栏第一层）：ScriptHost gather 前对被查询池 reserve
    // count+余量——窗口内合法 spawn/挂组件在余量内零重分配（收集指针免疫；
    // entBuf_/ptrBuf_ 同款"构造期零扩容"技术下沉到组件池）。nullptr = 不支持
    void (*reserveFn)(class Scene&, uint32_t) = nullptr;
    // 空池名入哈希开关（M9 批⑤）：true = 每帧无条件入哈希名流（既有组件 = 默认，
    // 金档哈希逐位不变）；false = 池空时组件名不入流、在场时名+实体 id 照常入流
    //——新增组件登记不得改变既有场景哈希流（零重录，见 M9 批⑤ D-⑤e）
    bool hashWhenEmpty = true;
};

class ComponentRegistry {
public:
    /// 登记入口（ComponentCatalog.cpp 在首次 Instance() 后顺序调用）
    uint16_t Register(const ComponentMeta& meta);

    const ComponentMeta* Find(const char* name) const;
    const ComponentMeta& At(uint16_t id) const;
    /// 按组件名查数组段（M2 特判路径；无返回 nullptr）
    static const ArraySegMeta* FindArraySeg(const char* compName);
    uint16_t Count() const { return (uint16_t)metas_.size(); }

    static ComponentRegistry& Instance(); // Meyers 单例：先于任何登记调用构造

private:
    ComponentRegistry() = default;
    std::vector<ComponentMeta> metas_;
};

/// 组件目录登记入口（定义在 Components/ComponentCatalog.cpp）
void RegisterAllComponents();

// ------------------------------------------------------------- inline 实现 --
inline ComponentRegistry& ComponentRegistry::Instance() {
    static ComponentRegistry inst;
    return inst;
}

inline uint16_t ComponentRegistry::Register(const ComponentMeta& meta) {
    LEMON_ASSERT(Find(meta.name) == nullptr, "component duplicate: %s", meta.name);
    ComponentMeta& slot = metas_.emplace_back(meta);
    slot.id = (uint16_t)(metas_.size() - 1);
    return slot.id;
}

inline const ComponentMeta* ComponentRegistry::Find(const char* name) const {
    for (const ComponentMeta& m : metas_)
        if (std::strcmp(m.name, name) == 0) return &m;
    return nullptr;
}

inline const ComponentMeta& ComponentRegistry::At(uint16_t id) const {
    LEMON_ASSERT(id < metas_.size(), "component id out of range");
    return metas_[id];
}

inline const ArraySegMeta* ComponentRegistry::FindArraySeg(const char* compName) {
    const ComponentMeta* m = Instance().Find(compName);
    return m ? m->arraySeg : nullptr;
}

} // namespace lemon::ecs
