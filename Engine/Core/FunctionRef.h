// Lemon 引擎 — 非拥有的可调用视图（ParallelFor / 查询回调等热路径传函数用）
// std::function 有类型擦除分配与间接开销；本视图仅持有指针，零分配，
// 代价是生命周期由调用方保证（仅用于同步调用栈内，不跨帧存储）。
// 只绑定左值（#13 M8.5 评审）：std::function/std::bind/函数返回的临时可调用体
// 在 full-expression 结束即析构——构造时 std::addressof(f) 取到的就是该临时，
// 「构造即悬垂」。限左值后临时在编译期被拒；直传字面 lambda 请先落具名局部
// （形如 auto fn = [&]{...}; foo(n, fn);——具名对象存活期覆盖整个调用）。
#pragma once

#include "Core/Log.h"

#include <memory>
#include <type_traits>
#include <utility>

namespace lemon {

template <typename Signature>
class FunctionRef;

template <typename Ret, typename... Args>
class FunctionRef<Ret(Args...)> {
public:
    FunctionRef() = default;

    template <typename F>
    requires(!std::is_same_v<std::decay_t<F>, FunctionRef> &&
             std::is_lvalue_reference_v<F>)
    FunctionRef(F&& f)
        : callable_(reinterpret_cast<const void*>(std::addressof(f))),
          invoke_([](const void* p, Args... args) -> Ret {
              return (*reinterpret_cast<const std::decay_t<F>*>(p))(
                  std::forward<Args>(args)...);
          }) {}

    Ret operator()(Args... args) const {
        LEMON_ASSERT(invoke_, "FunctionRef: invoke on unbound (default-constructed)");
        return invoke_(callable_, std::forward<Args>(args)...);
    }

private:
    const void* callable_ = nullptr;
    Ret (*invoke_)(const void*, Args...) = nullptr;
};

} // namespace lemon
