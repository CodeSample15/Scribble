#pragma once

#include <thread>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <functional>

#include "utils/AST.hpp"

#define SCRIBBLE_NUM_REP int32_t
#define SCRIBBLE_FLOAT_REP double

#define SymbolTableValues std::vector< std::pair< std::string, Interpreter::AnyValue > >
#define UserDefinedFuncMap std::unordered_map<std::string, std::shared_ptr<AST_Node>>
#define PreMadeFunctions std::unordered_map<std::string, std::function<Interpreter::AnyValue(std::vector<Interpreter::AnyValue>)>>

// function modifiers
#define COROUTINE_MODIFIER "coroutine"

namespace Interpreter {
    enum EVAL_RES_TYPE : uint8_t {
        None,

        Num,
        Float,
        Bool,
        String,
        GameObject,
        Prefab,
        RETURN, // for returning from a function without a value. TODO: change this logic this is confusing af to read
    };

    struct AnyValue {
        std::vector<int>      dimension;
        std::shared_ptr<void> value;
        EVAL_RES_TYPE         type;
    };

    struct SharedSymbol {
        AnyValue                    value;
        std::string                 name;
        std::shared_ptr<std::mutex> symbol_mutex;
    };

    struct SymbolTable {
        std::shared_ptr<SymbolTable> parent;
        SymbolTableValues            values;
    };

    extern std::vector<SharedSymbol> GlobalValues;
    extern SymbolTableValues BuiltInVariables;

    // Multithreading context variables
    extern std::shared_ptr<bool> ThreadStopFlag;            // Global flag that will stop all concurrent threads from running once the main Scribble thread is shut down
    extern std::shared_ptr<std::thread::id> MainThreadID;   // ID of main thread (keep SFML from running in separate threads)

    extern std::shared_ptr<AST_Node> StartFunction;
    extern std::shared_ptr<AST_Node> UpdateFunction;
    extern UserDefinedFuncMap Functions;
    extern PreMadeFunctions BuiltInFunctions;
    extern std::unordered_map<std::string, EVAL_RES_TYPE> ValidDTypes;

    void InitRuntime();

    /*
        Eval is a recursive function that converts a node in an AST to an AnyValue, which as the name suggests can represent any value.

        Params:
            - root: The node to start a tree-walk evaluation from

            - returnContext: A pointer to a shared resource between each recursive call. If a function returns, 
            it will set the value pointed to by returnContext to the return value. All other recursive calls will see this change
            and stop evaluating. 

            - ownedGlobalVariables: a vector that keeps track of each owned global variables by this call to eval. This prevents
            deadlock when attempting to access multiple global variables since the same lock won't be acquired twice.

            - memTable: a pointer to the function call's memory table.

            - readOnlyStopFlag: Only used for coroutines, this will be set to true when the function should terminate immediately, regardless
            of how much more it needs to execute. This is to keep shutdown of Scribble programs quick when the main thread terminates.

    */
    AnyValue eval(std::shared_ptr<AST_Node> root, std::shared_ptr<AnyValue> returnContext, std::shared_ptr<std::vector<size_t>> ownedGlobalVariables=nullptr, std::shared_ptr<SymbolTable> memTable=nullptr);
}