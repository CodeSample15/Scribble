#include "utils/helpers.hpp"
#include "runtime/templates.hpp"
#include "debug.hpp"

using namespace Interpreter;
using namespace std;

string Utils::toAbsolutePath(string relative) {
    // a bit hacky, but way simpler than whatever the hell Windows has for this type of functionality
    string oldPath = filesystem::current_path().string();
    filesystem::current_path(filesystem::path{relative}.remove_filename());
    string newPath = (filesystem::current_path() / filesystem::path{relative}.filename()).string();
    filesystem::current_path(filesystem::path{oldPath});
    return newPath;
}

void Utils::ASSERT_MAIN_THREAD(string funcName) {
    if(Interpreter::MainThreadID != nullptr && *Interpreter::MainThreadID != this_thread::get_id()) \
        throw ScribbleErr{0, 0, "Function '" + funcName + "' can only be called from main thread", ERR_TYPE::ILLEGAL_CALL};
}

void Utils::checkForAllowedDtype(AnyValue val, vector<EVAL_RES_TYPE> dtypes, shared_ptr<AST_Node> &node) {
    for(EVAL_RES_TYPE &t : dtypes) {
        if(val.type == t) return;
    }

    throwScribbleError(node, "Invalid value for datatype", ERR_TYPE::INVALID_ASSIGNMENT);
}

// returns true if the passed type is a primitive type
bool Utils::isPrimitive(EVAL_RES_TYPE t) {
    return t == EVAL_RES_TYPE::Bool || t == EVAL_RES_TYPE::Float || t == EVAL_RES_TYPE::Num;
}

bool Utils::isLockable(EVAL_RES_TYPE t) {
    switch(t) {
        case Num:
        case Float:
        case Bool:
        case String:
        case Texture:
        return true;
        default:
        return false;
    }
}

bool Utils::isMatrix(Interpreter::AnyValue &val) {
    return val.dimension.size() != 1 || val.dimension[0] != 1;
}

shared_ptr<void> Utils::defaultValueFor(EVAL_RES_TYPE resType) {
    switch(resType) {
        case EVAL_RES_TYPE::None:
            return make_shared<int>(0); // Trying to avoid the existence of nullptrs
        case EVAL_RES_TYPE::Num:
            return make_shared<SCRIBBLE_NUM_REP>(0);
        case EVAL_RES_TYPE::Float:
            return make_shared<SCRIBBLE_FLOAT_REP>(0);
        case EVAL_RES_TYPE::Bool:
            return make_shared<bool>(false);
        case EVAL_RES_TYPE::String:
            return make_shared<string>("");
        case EVAL_RES_TYPE::Texture:
            return make_shared<sf::Texture>();
        case EVAL_RES_TYPE::GameObject:
            return make_shared<TemplateObjects::GameObject>();
        default: // No default for prefab since that should be handled by the interpreter (need the name of the prefab we're making)
            break; // TODO: custom values
    }

    return make_shared<int>(0);
}

// Make a duplicate of a variable (single value only, use duplicateMatrix for multiple values)
shared_ptr<void> Utils::duplicateValue(EVAL_RES_TYPE type, shared_ptr<void> val) {
    switch(type) {
        case EVAL_RES_TYPE::None:
            return make_shared<int>(0);
        case EVAL_RES_TYPE::Num:
            return make_shared<SCRIBBLE_NUM_REP>(*(SCRIBBLE_NUM_REP*)val.get());
        case EVAL_RES_TYPE::Float:
            return make_shared<SCRIBBLE_FLOAT_REP>(*(SCRIBBLE_FLOAT_REP*)val.get());
        case EVAL_RES_TYPE::Bool:
            return make_shared<bool>(*(bool*)val.get());
        case EVAL_RES_TYPE::String:
            return make_shared<string>(*(string*)val.get());
        case EVAL_RES_TYPE::Texture:
            return make_shared<sf::Texture>(*(sf::Texture*)val.get());
        case EVAL_RES_TYPE::GameObject: {
            TemplateObjects::GameObject clone((TemplateObjects::GameObject*)val.get());
            return make_shared<TemplateObjects::GameObject>(clone);
        }
        case EVAL_RES_TYPE::Prefab:
            return make_shared<TemplateObjects::Prefab>((TemplateObjects::Prefab*)val.get());
        default:
            break; // TODO: custom values
    }

    return make_shared<int>(0);
}

// similar to newArrayOfShape below, recursively traverse array and copy the values in the array
std::shared_ptr<void> Utils::duplicateMatrix(vector<int> shape, EVAL_RES_TYPE dtype, shared_ptr<void> val, bool isGlobal) {
    auto arr = make_shared<vector<AnyValue>>();
    auto start = shape.begin()+1;
    vector<int> subShape(start, shape.end());

    auto subMatrix = *(vector<AnyValue>*)val.get();

    for(int i=0; i<shape[0]; i++) {
        if(shape.size() == 1) {
            arr->push_back(AnyValue {
                {1},
                duplicateValue(dtype, subMatrix[i].value),
                isGlobal ? make_shared<mutex>() : nullptr,
                dtype
            });
        } else {
            arr->push_back(AnyValue {
                subShape,
                duplicateMatrix(subShape, dtype, subMatrix[i].value, isGlobal),
                nullptr,
                dtype
            });
        }
    }

    return arr;
}

// recursive method of creating a new <<matrix of variable size
shared_ptr<void> Utils::newArrayOfShape(vector<int> shape, EVAL_RES_TYPE dtype, bool isGlobal) {
    auto arr = make_shared<vector<AnyValue>>();
    auto start = shape.begin()+1;
    vector<int> sub(start, shape.end());

    for(int i=0; i<shape[0]; i++) {
        if(shape.size() == 1) {
            arr->push_back(AnyValue {
                {1},
                defaultValueFor(dtype),
                isGlobal ? make_shared<mutex>() : nullptr,
                dtype
            });
        } else {
            arr->push_back(AnyValue {
                sub,
                newArrayOfShape(sub, dtype, isGlobal),
                nullptr,
                dtype
            });
        }
    }

    return arr;
}

AnyValue Utils::valueFromArrayIndex(AnyValue arr, vector<int> index) {
    // bounds check
    if(index.size() == 0 || index[0] < 0 || index[0] >= arr.dimension[0])
        throwScribbleError(nullptr, "Array index out of bounds", ERR_TYPE::OOB);
    
    // I'm so sorry for this line
    // Getting the "index[0]" index from the array casted from a void pointer
    AnyValue res = (*(vector<AnyValue>*)arr.value.get()) [index[0]];

    if(index.size() == 1)
        return res;

    auto start = index.begin()+1;
    vector<int> sub(start, index.end());
    return valueFromArrayIndex(res, sub);
}

pair<shared_ptr<void>, EVAL_RES_TYPE> Utils::castNumValue(double val, EVAL_RES_TYPE type1, EVAL_RES_TYPE type2) {
    if(type1 == type2 && type1 == EVAL_RES_TYPE::Num)
        return {make_shared<SCRIBBLE_NUM_REP>((SCRIBBLE_NUM_REP)val), EVAL_RES_TYPE::Num};
    return {make_shared<SCRIBBLE_FLOAT_REP>((SCRIBBLE_FLOAT_REP)val), EVAL_RES_TYPE::Float};
}

double Utils::extractNumValue(AnyValue &val, shared_ptr<AST_Node> node) {
    // Check if this is an array and if so, throw because we can't get a single value
    if(isMatrix(val))
        throwScribbleError(node, "Expected value, got collection", ERR_TYPE::BAD_TYPE);

    switch(val.type) {
        case EVAL_RES_TYPE::None:
            throwScribbleError(node, "None", ERR_TYPE::BAD_TYPE);
        case EVAL_RES_TYPE::Num:
            return *(SCRIBBLE_NUM_REP*)val.value.get();
        case EVAL_RES_TYPE::Float:
            return *(SCRIBBLE_FLOAT_REP*)val.value.get();
        case EVAL_RES_TYPE::Bool:
            return *(bool*)val.value.get() ? 1 : 0;
        case EVAL_RES_TYPE::String:
            throwScribbleError(node, "String", ERR_TYPE::BAD_TYPE);
        case EVAL_RES_TYPE::Texture:
            throwScribbleError(node, "Texture", ERR_TYPE::BAD_TYPE);
        case EVAL_RES_TYPE::GameObject:
            throwScribbleError(node, "GameObject", ERR_TYPE::BAD_TYPE);
        case EVAL_RES_TYPE::Prefab:
            throwScribbleError(node, "Prefab", ERR_TYPE::BAD_TYPE);
        default:
            throwScribbleError(node, "Unknown", ERR_TYPE::BAD_TYPE);
    }

    return 0;
}

void Utils::castAndAssign(AnyValue &val, double newVal, bool inPlace) {
    switch(val.type) {
         case EVAL_RES_TYPE::Num:
            if(inPlace)
                *(SCRIBBLE_NUM_REP*)val.value.get() = (SCRIBBLE_NUM_REP)newVal;
            else
                val.value = make_shared<SCRIBBLE_NUM_REP>((SCRIBBLE_NUM_REP)newVal);
            break;
        case EVAL_RES_TYPE::Float:
            if(inPlace)
                *(SCRIBBLE_FLOAT_REP*)val.value.get() = (SCRIBBLE_FLOAT_REP)newVal;
            else
                val.value = make_shared<SCRIBBLE_FLOAT_REP>((SCRIBBLE_FLOAT_REP)newVal);
            break;
        case EVAL_RES_TYPE::Bool:
            if(inPlace)
                *(bool*)val.value.get() = (bool)newVal;
            else
                val.value = make_shared<bool>((bool)newVal);
            break;
        default:
            log("Interpreter -> castAndAssign: Unexpected data type"); // Technically a developer error, not a user error, no need to throw
            break;
    }
}

void Utils::indexVariable(Executor &e, AnyValue* val, AST_Node* idx, MutexPtrVec &ownedLocks, shared_ptr<SymbolTable> memTable) {
    vector<int> index;
    for(auto &indexNode : idx->children) {
        AnyValue dim = e.eval(indexNode, nullptr, ownedLocks, memTable);
        index.push_back(
            extractNumValue(dim, indexNode)
        );
    }

    *val = valueFromArrayIndex(*val, index);
}

shared_ptr<SymbolTable> Utils::createMemTableFromArgs(shared_ptr<AST_Node> root, param_collection_t params, vector<AnyValue> args, bool forcePassByValue) {
    // create stack / scope
    auto funMemTable = make_shared<SymbolTable>();
    funMemTable->parent = nullptr;

    // check if args match params
    if(args.size() == params.size()) {
        for(size_t i=0; i<args.size(); i++) {
            string name = params[i].second;

            // check for matrices
            if(params[i].first.second) {
                if(!isMatrix(args[i]))
                    throwScribbleError(root->children[1], "Expected collection, got single value", ERR_TYPE::INVALID_FUN_CALL);

                if(forcePassByValue) {
                    AnyValue copy;
                    copy.dimension = args[i].dimension;
                    copy.type = args[i].type;
                    copy.mu = nullptr;
                    copy.value = duplicateMatrix(args[i].dimension, args[i].type, args[i].value, false);

                    funMemTable->values.push_back({ name, copy });
                } else {
                    funMemTable->values.push_back({ name, args[i] });
                }
            }
            else if(isPrimitive(params[i].first.first) && isPrimitive(args[i].type)) {
                // convert the passed argument to a numerical value and then recast to target parameter type
                double rawArg = extractNumValue(args[i], root);

                // reassign type and automatically cast
                args[i].type = params[i].first.first;
                castAndAssign(args[i], rawArg);

                funMemTable->values.push_back({ name, args[i] });
            }
            else if(!isPrimitive(params[i].first.first) && !isPrimitive(args[i].type)) {
                if(params[i].first.first == args[i].type) {
                    // pass by reference
                    if(forcePassByValue) {
                        AnyValue copy;
                        copy.dimension = args[i].dimension;
                        copy.type = args[i].type;
                        copy.value = duplicateValue(args[i].type, args[i].value);

                        // add the copied value to the stack
                        funMemTable->values.push_back({ name, copy });
                    } else {
                        funMemTable->values.push_back({ name, args[i] });
                    }
                } else {
                    // big nasty hack to avoid segfaults when a thread is stopped
                    // just throw an empty error, it doesn't matter what it contains, as long as we avoid throwing an actual error
                    if(Interpreter::ThreadStopFlag!=nullptr && *Interpreter::ThreadStopFlag) throw ScribbleErr{};

                    throwScribbleError(root->children[1], "Expected type '" + data_type_to_string(params[i].first.first) + "', got '" + data_type_to_string(args[i].type) + "'", ERR_TYPE::BAD_TYPE);
                }
            }
            else {
                if(Interpreter::ThreadStopFlag!=nullptr && *Interpreter::ThreadStopFlag) throw ScribbleErr{};
                throwScribbleError(root->children[1], "Expected type '" + data_type_to_string(params[i].first.first) + "', got '" + data_type_to_string(args[i].type) + "'", ERR_TYPE::BAD_TYPE);
            }
        }
    } else {
        if(Interpreter::ThreadStopFlag!=nullptr && *Interpreter::ThreadStopFlag) throw ScribbleErr{};
        throwScribbleError(root->children[0], "Invalid number of arguments. Expected: " + to_string(params.size()) + ", got: " + to_string(args.size()), ERR_TYPE::INVALID_FUN_CALL);  
    }

    return funMemTable;
}

param_collection_t Utils::getFuncParamsFromNode(Executor &e, std::shared_ptr<AST_Node> node) {
    param_collection_t params;
    for(auto &child : node->children) {
        if(child->type == NODE_TYPE::PARAMETERS) {
            for(size_t i=0; i<child->children.size()-1; i+=2) {
                EVAL_RES_TYPE type = dtypeFromIdent(e, child->children[i]);
                bool isArray = child->children[i]->children.size() > 0;

                string name = child->children[i+1]->tok->lexeme;
                
                params.push_back({{type, isArray}, name});
            }

            break;
        }
    }
    return params;
}

EVAL_RES_TYPE Utils::dtypeFromIdent(Executor &e, shared_ptr<AST_Node> node) {
    if(node == nullptr || node->type != NODE_TYPE::VAR_TYPE)
        throwScribbleError(node, "Variable type", ERR_TYPE::EXPECTED);

    auto it = e.ValidDTypes.find(node->tok->lexeme);

    if(it == e.ValidDTypes.end()) 
        throwScribbleError(node, "Data type not recognized", ERR_TYPE::UNKNOWN_DTYPE);

    return it->second;
}

void Utils::throwScribbleError(shared_ptr<AST_Node> node, string message, ERR_TYPE type, shared_ptr<ScribbleErr> parent) {
    size_t l = 0, c = 0;

    if(node != nullptr && node->tok != nullptr) {
        l = node->tok->line;
        c = node->tok->start_col;
    }

    throw ScribbleErr {l, c, message, type, parent};
}