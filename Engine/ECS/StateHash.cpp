// Lemon 引擎 — 确定性状态哈希实现
#include "ECS/StateHash.h"

#include <cstring>
#include <utility>

#include "ECS/ComponentRegistry.h"
#include "ECS/Tilemap.h"

namespace lemon::ecs {
namespace {

struct Hasher {
    uint64_t h = 1469598103934665603ull; // FNV-1a offset basis

    void Bytes(const void* p, size_t n) {
        const uint8_t* b = (const uint8_t*)p;
        for (size_t i = 0; i < n; ++i) {
            h ^= b[i];
            h *= 1099511628211ull; // FNV prime
        }
    }
    void U64(uint64_t v) { Bytes(&v, 8); }
};

// 字段有效字节数（FieldType → 宽度；数组段特判见下）
size_t FieldWidth(FieldType t) {
    switch (t) {
    case FieldType::Float:
    case FieldType::Int32:
    case FieldType::UInt32: return 4;
    case FieldType::Double:
    case FieldType::UInt64: return 8;
    case FieldType::Int16:
    case FieldType::UInt16: return 2;
    case FieldType::Int8:
    case FieldType::UInt8:
    case FieldType::Bool: return 1;
    case FieldType::Vec2: return 8;
    case FieldType::EntityRef: return 8;
    case FieldType::TeamRef: return 4;
    case FieldType::Blob24: return 24;
    }
    return 0;
}

void HashComponent(Entity e, const void* comp, void* ctx) {
    auto* pair = (std::pair<Hasher, const ComponentMeta*>*)ctx;
    Hasher& h = pair->first;
    const ComponentMeta& m = *pair->second;

    h.U64(e.id);
    for (uint16_t f = 0; f < m.fieldCount; ++f) {
        const FieldMeta& fm = m.fields[f];
        h.Bytes((const char*)comp + fm.offset, FieldWidth(fm.type));
        h.Bytes(fm.name, std::strlen(fm.name)); // 字段名入哈希（schema 漂移即分歧）
    }

    // 定长数组段：按 count（或定长容量）哈希元素原始字节（M5 数组元数据化后并表）
    if (m.arraySeg) {
        const ArraySegMeta& seg = *m.arraySeg;
        uint32_t n = seg.maxCount;
        if (seg.countOffset != 0xFFFF) n = *(const uint8_t*)((const char*)comp + seg.countOffset);
        if (n > seg.maxCount) n = seg.maxCount;
        h.Bytes((const char*)comp + seg.offset, (size_t)seg.elemSize * n);
    }
}

} // namespace

uint64_t ComputeStateHash(Scene& scene) {
    auto& reg = ComponentRegistry::Instance();
    Hasher h;
    for (uint16_t id = 0; id < reg.Count(); ++id) {
        const ComponentMeta& m = reg.At(id);
        // M9 批⑤：hashWhenEmpty=false 的组件池空时名不入流——登记新组件不改变
        // 既有场景哈希（金档零重录）；既有组件默认 true 逐位不变。
        if (!m.hashWhenEmpty && m.countFn && m.countFn(scene) == 0) continue;
        h.Bytes(m.name, std::strlen(m.name));
        std::pair<Hasher, const ComponentMeta*> ctx{h, &m};
        m.forEachFn(scene, HashComponent, &ctx);
        h = ctx.first;
    }
    // tilemap 贡献（M9 批① T4；ADR-021 D3；M12 批③ / ADR-027 D7）：仅有网格才入
    // 哈希流——空态零字节，无 tilemap 的金档逐位不变（零重录结构性保证）。哈希面
    // = w,h,cell,layerCount + 按数组序逐层 collision,enabled,tilesetGuid,tiles 原始
    // 字节（状态基非序列化基：同网格异 RLE 编码必须同哈希，D-①d）。图层名 / order /
    // id / 锁不入哈希；无层（空图）= 同样不写键（Save 亦不写段）。
    // M14 批②a（ADR-029 D3，D-②-7）：地形层在 tiles 字节之后追加 tag=1(1B) +
    // U64(格数) + terrains 原始字节；普通层零新增字节（既有场景哈希逐位不变）。
    // 地形定义引用 = tilesetGuid + 格内 id（定义表 id/level/blocking 不入流）。
    // M14 批②b（ADR-029 D11 / D-②-2 来源位平面）：层数组之后，blocked 任一位置位
    // 才追加 tag=2(1B) + U64(size) + 原始字节（门 = 扫一遍，不依赖归一化）；空 /
    // 全零 = 零字节（无阻挡场景逐位不变）。
    if (const TilemapData* tm = scene.Tilemap(); tm && !tm->layers.empty()) {
        h.U64(tm->w);
        h.U64(tm->h);
        h.U64(tm->cell);
        h.U64(tm->LayerCount());
        for (const TilemapLayer& layer : tm->layers) {
            const uint8_t collision = layer.collision ? 1 : 0;
            const uint8_t enabled = layer.enabled ? 1 : 0;
            h.Bytes(&collision, 1);
            h.Bytes(&enabled, 1);
            h.U64(layer.tilesetGuid);
            h.Bytes(layer.tiles.data(), layer.tiles.size() * sizeof(uint32_t));
            if (layer.kind == TilemapLayerKind::Terrain) {
                const uint8_t tag = 1;
                h.Bytes(&tag, 1);
                h.U64(layer.terrains.size());
                h.Bytes(layer.terrains.data(),
                        layer.terrains.size() * sizeof(uint32_t));
            }
        }
        bool anyBlock = false;
        for (uint8_t b : tm->blocked)
            if (b != 0) {
                anyBlock = true;
                break;
            }
        if (anyBlock) {
            const uint8_t tag = 2;
            h.Bytes(&tag, 1);
            h.U64(tm->blocked.size());
            h.Bytes(tm->blocked.data(), tm->blocked.size());
        }
    }
    return h.h;
}

} // namespace lemon::ecs
