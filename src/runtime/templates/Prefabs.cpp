#include "runtime/templates.hpp"
#include "utils/helpers.hpp"
#include "err.hpp"
#include "debug.hpp"

#define NOVALUE AnyValue{{}, nullptr, nullptr, EVAL_RES_TYPE::None}

using namespace std;
using namespace Interpreter;

TemplateObjects::Prefab::Prefab(string objName, pair<SymbolTableValues, UserDefinedFuncMap> structure) {
    type = objName;
    variables = structure.first;
    functions = structure.second;
}

TemplateObjects::Prefab::Prefab(Prefab* other) {
    // copy over variables
    for(auto &[name, otherAnyVal] : other->variables) {
        AnyValue copiedVal;
        copiedVal.type = otherAnyVal.type;
        copiedVal.dimension = otherAnyVal.dimension;
        copiedVal.mu = nullptr;

        if(Utils::isMatrix(otherAnyVal))
            copiedVal.value = Utils::duplicateMatrix(otherAnyVal.dimension, otherAnyVal.type, otherAnyVal.value, true);
        else {
            if(Utils::isLockable(copiedVal.type))
                copiedVal.mu = make_shared<mutex>();
            copiedVal.value = Utils::duplicateValue(otherAnyVal.type, otherAnyVal.value);
        }
            
        variables.push_back({name, copiedVal});
    }

    // copy over pointers to functions
    functions = other->functions;
}

AnyValue TemplateObjects::Prefab::CallFunction(Executor &e, string name, vector<AnyValue> args) {
    auto funcSearch = functions.find(name);
    if(funcSearch == functions.end()) 
        throw ScribbleErr{0,0, "Function '" + name + "' doesn't exist", ERR_TYPE::INVALID_FUN_CALL};
    auto funPtr = funcSearch->second;

    // prep the environment
    auto params = Utils::getFuncParamsFromNode(e, funPtr);
    auto funMemTable = Utils::createMemTableFromArgs(nullptr, params, args);

    // add the object's own variables to the stack
    for(auto &var : variables)
        funMemTable->values.push_back(var);

    // create the function return context
    auto funcReturnCtx = make_shared<AnyValue>();
    funcReturnCtx->type = EVAL_RES_TYPE::EMPTY;

    // execute the function body
    MutexPtrVec ownedLocksTmp;
    e.eval(funPtr->children[funPtr->children.size()-1], funcReturnCtx, ownedLocksTmp, funMemTable);

    // we need to return the value stored in the return context since the eval statement above runs a body. Bodies don't return anything, but they do set the
    // return context if `return` is called.
    return *funcReturnCtx;
}

AnyValue TemplateObjects::Prefab::GetValue(Executor &, string name) {
    for(auto &[searchName, var] : variables) {
        if(searchName == name)
            return var;
    }

    throw ScribbleErr{0,0,"Variable '" + name + "' not found.", ERR_TYPE::INVALID_SYMBOL};
    return NOVALUE;
}