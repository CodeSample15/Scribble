#pragma once

#include <shared_mutex>

#include "interpreter.hpp"
#include "runtime/concurrent.hpp"

#define PRINT_FUNC_NAME "print"
#define SHAPE_FUNC_NAME "shape"
#define LEN_FUNC_NAME "len"
#define WAIT_FUNC_NAME "wait"
#define ASYNC_FUNC_NAME "async"

namespace BuiltIn {
    extern std::shared_mutex BuiltInVarMut;

    void init(SymbolTableValues &memory, PreMadeFunctions &funcs);
    void assignThreadManager(Concurrent::ThreadManager* tmanager);
    void update(SymbolTableValues &memory);
}