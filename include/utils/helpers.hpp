#pragma once

#include <functional>

#include "interpreter.hpp"
#include "err.hpp"

// the bool is to indicate whether or not the parameter is an array
#define param_collection_t std::vector<std::pair<std::pair<Interpreter::EVAL_RES_TYPE, bool>, std::string>>

//TODO: organize this mess
namespace Utils {
    // File related helper functions
    std::string toAbsolutePath(std::string relative);

    // Threading helper functions
    void ASSERT_MAIN_THREAD(std::string funcName);

    // Interpreter helper functions:
    void checkForAllowedDtype(Interpreter::AnyValue val, std::vector<Interpreter::EVAL_RES_TYPE> dtypes, std::shared_ptr<AST_Node> &node);
    bool isPrimitive(Interpreter::EVAL_RES_TYPE t); // returns true if the passed type is a primitive type
    bool isLockable(Interpreter::EVAL_RES_TYPE t); // returns true if the variable type can have a lock applied to it (does not check for dimensionality)
    bool isMatrix(Interpreter::AnyValue &val);
    std::shared_ptr<void> defaultValueFor(Interpreter::EVAL_RES_TYPE);
    std::shared_ptr<void> duplicateValue(Interpreter::EVAL_RES_TYPE, std::shared_ptr<void>);
    std::shared_ptr<void> duplicateMatrix(std::vector<int> shape, Interpreter::EVAL_RES_TYPE dtype, std::shared_ptr<void> val, bool isGlobal);
    std::shared_ptr<void> newArrayOfShape(std::vector<int> shape, Interpreter::EVAL_RES_TYPE dtype, bool isGlobal);
    Interpreter::AnyValue valueFromArrayIndex(Interpreter::AnyValue arr, std::vector<int> index);
    std::pair<std::shared_ptr<void>, Interpreter::EVAL_RES_TYPE> castNumValue(double val, Interpreter::EVAL_RES_TYPE type1, Interpreter::EVAL_RES_TYPE type2);
    double extractNumValue(Interpreter::AnyValue &val, std::shared_ptr<AST_Node> node);
    void castAndAssign(Interpreter::AnyValue &val, double newVal, bool inPlace=false);
    void indexVariable(Interpreter::Executor &e, Interpreter::AnyValue* val, AST_Node* idx, MutexPtrVec &ownedLocks, std::shared_ptr<Interpreter::SymbolTable> memTable);
    std::shared_ptr<Interpreter::SymbolTable> createMemTableFromArgs(std::shared_ptr<AST_Node> root, param_collection_t params, std::vector<Interpreter::AnyValue> args, bool forcePassByValue=false);
    param_collection_t getFuncParamsFromNode(Interpreter::Executor &e, std::shared_ptr<AST_Node> node);
    Interpreter::EVAL_RES_TYPE dtypeFromIdent(Interpreter::Executor &e, std::shared_ptr<AST_Node> node);

    void throwScribbleError(std::shared_ptr<AST_Node> node, std::string message, ERR_TYPE type, std::shared_ptr<ScribbleErr> parent=nullptr);

    // Helper classes
    class ContextManager {
    public:
        ContextManager(std::function<void()> onDestroy) {
            this->onDestroy = onDestroy;
        }

        ~ContextManager() {
            onDestroy();
        }
    private:
        std::function<void()> onDestroy;
    };
}