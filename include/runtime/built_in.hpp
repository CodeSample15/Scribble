#pragma once

#include <shared_mutex>

#include "interpreter.hpp"
#include "runtime/concurrent.hpp"

#define PRINT_FUNC_NAME "print"
#define SHAPE_FUNC_NAME "shape"
#define LEN_FUNC_NAME "len"
#define WAIT_FUNC_NAME "wait"
#define ASYNC_FUNC_NAME "async"

// math related
#define SQRT_FUNC_NAME "sqrt"
#define CEIL_FUNC_NAME "ceil"
#define FLOOR_FUNC_NAME "floor"
#define ROUND_FUNC_NAME "round"
#define COS_FUNC_NAME "cos"
#define SIN_FUNC_NAME "sin"
#define TAN_FUNC_NAME "tan"
#define ABS_FUNC_NAME "abs"

// random
#define RAND_FUNC_NAME "rand"
#define RAND_RANGE_FUNC_NAME "randRange"

// drawing
#define LINE_FUNC_NAME "drawLine"

namespace BuiltIn {
    extern std::shared_mutex BuiltInVarMut;

    void init(SymbolTableValues &memory, PreMadeFunctions &funcs);
    void assignThreadManager(Concurrent::ThreadManager* tmanager);
    void update(SymbolTableValues &memory);
}