#include "runtime/templates.hpp"
#include "utils/helpers.hpp"
#include "err.hpp"
#include "debug.hpp"

#define NOVALUE AnyValue{{}, nullptr, nullptr, EVAL_RES_TYPE::None}

using namespace std;
using namespace Interpreter;

unordered_map<string, pair<SymbolTableValues, UserDefinedFuncMap>> TemplateObjects::Prefab::definedPrefabs;

TemplateObjects::Prefab::Prefab(string objName) {
    type = "UNDEFINED"; // default type if the variable is not assigned. SHOULD NOT create issues because the Scribble interpreter should catch the incorrect prefab name before constructing this

    // attempt to find the requested object name and throws an error if not
    auto search = definedPrefabs.find(objName);
    if(search == definedPrefabs.end()) throw ScribbleErr{0,0,"Prefab does not exist",ERR_TYPE::UNKNOWN_DTYPE};

    type = objName;
    variables = search->second.first;
    functions = search->second.second;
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

void TemplateObjects::Prefab::registerNewPrefab(Executor &e, string name, SymbolTableValues variables, UserDefinedFuncMap functions) {
    // TODO: this method isn't going to work when we have file imports
    if(e.ValidDTypes.find(name)!=e.ValidDTypes.end())
        throw ScribbleErr{0,0,"Prefab '" + name + "' is already defined",ERR_TYPE::BAD_NAME};

    // check to see which variables need locks
    for(auto &v : variables) {
        if(!Utils::isMatrix(v.second) && Utils::isLockable(v.second.type))
            v.second.mu = make_shared<mutex>();
        else
            v.second.mu = nullptr;
    }

    definedPrefabs.insert({name, {variables, functions}});
    e.ValidDTypes.insert({name, EVAL_RES_TYPE::Prefab});
}