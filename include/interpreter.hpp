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
#define MutexPtrVec std::vector<std::shared_ptr<std::mutex>>

// function modifiers
#define COROUTINE_MODIFIER "coroutine"

namespace Interpreter {
    enum EVAL_RES_TYPE : uint8_t {
        EMPTY,  // This value is completely empty, not even populated with None

        None,   // None technically counts as a value, where EMPTY really just means there's nothing there (value is a placeholder)
        Num,
        Float,
        Bool,
        String,
        Texture,
        GameObject,
        Prefab,

        Imported
    };

    struct AnyValue {
        std::vector<int>            dimension;
        std::shared_ptr<void>       value;
        std::shared_ptr<std::mutex> mu;
        EVAL_RES_TYPE               type;
    };

    struct SymbolTable {
        std::shared_ptr<SymbolTable> parent;
        SymbolTableValues            values;
    };

    extern SymbolTableValues BuiltInVariables;
    extern PreMadeFunctions BuiltInFunctions;

    // Multithreading context variables
    extern std::shared_ptr<std::atomic<bool>> ThreadStopFlag;   // Global flag that will stop all concurrent threads from running once the main Scribble thread is shut down
    extern std::shared_ptr<std::thread::id> MainThreadID;       // ID of main thread (keep SFML from running in separate threads)

    extern std::shared_ptr<AST_Node> StartFunction;
    extern std::shared_ptr<AST_Node> UpdateFunction;

    void InitRuntime();

    class Executor {
    public:
        Executor();

        SymbolTableValues GlobalMemory;
        UserDefinedFuncMap Functions;
        std::unordered_map<std::string, EVAL_RES_TYPE> ValidDTypes;

        std::string moduleSrcPath;
        std::shared_ptr<std::string> moduleSrcCode; // used for printing error messages
        std::vector<std::string> parentImports; // used to track circular imports 

        static Executor* mainModulePtr;

        void importPrefabsFrom(Executor* other, std::string modName); // retrieves all defined prefabs from the "other" executor, adds a module prefix to their names and adds them to the importedPrefabs map

        /*
            Eval is a recursive function that converts a node in an AST to an AnyValue, which as the name suggests can represent any value.

            Params:
                - root: The node to start a tree-walk evaluation from

                - returnContext: A pointer to a shared resource between each recursive call. If a function returns, 
                it will set the value pointed to by returnContext to the return value. All other recursive calls will see this change
                and stop evaluating. 

                - ownedLocks: a vector that keeps track of each owned global variables by this call to eval. This is used to prevent deadlock
                when the same shared resource is referenced more than once in one line of execution

                - memTable: a pointer to the function call's memory table.

                - readOnlyStopFlag: Only used for coroutines, this will be set to true when the function should terminate immediately, regardless
                of how much more it needs to execute. This is to keep shutdown of Scribble programs quick when the main thread terminates.

        */
        AnyValue eval(std::shared_ptr<AST_Node> root, std::shared_ptr<AnyValue> returnContext, MutexPtrVec &ownedLocks, std::shared_ptr<SymbolTable> memTable=nullptr);
    private:
        std::unordered_map<std::string, std::pair<SymbolTableValues, UserDefinedFuncMap>> definedPrefabs;
        std::unordered_map<std::string, std::pair<SymbolTableValues, UserDefinedFuncMap>> importedPrefabs; // prefabs that have a module prefix
    };
}