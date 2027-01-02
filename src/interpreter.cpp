#include <cmath>
#include <algorithm>
#include <thread>
#include <filesystem>

#include "interpreter.hpp"
#include "runtime/built_in.hpp"
#include "runtime/templates.hpp"
#include "runtime/graphics.hpp"
#include "utils/helpers.hpp"
#include "debug.hpp"

using namespace Interpreter;
using namespace Utils;
using namespace std;

SymbolTableValues Interpreter::BuiltInVariables;
PreMadeFunctions Interpreter::BuiltInFunctions;

shared_ptr<atomic<bool>> Interpreter::ThreadStopFlag = nullptr;
shared_ptr<thread::id> Interpreter::MainThreadID = nullptr;

shared_ptr<AST_Node> Interpreter::StartFunction = nullptr;
shared_ptr<AST_Node> Interpreter::UpdateFunction = nullptr;

// functions that have been labeled as coroutines and will start running on their on in a separate thread
static vector<shared_ptr<AST_Node>> CoroutineFunctions;

// Helper functions
shared_ptr<SymbolTable> newScopeWithParent(shared_ptr<SymbolTable> parent);
void clearLocks(MutexPtrVec &locks);
void acquireLock(shared_ptr<mutex> mu, MutexPtrVec &locks);

void Interpreter::InitRuntime() {
    StartFunction = nullptr;
    UpdateFunction = nullptr;

    BuiltIn::init(BuiltInVariables, BuiltInFunctions);
}

// executor class

Executor* Interpreter::Executor::mainModulePtr = nullptr;

Interpreter::Executor::Executor() {
    ValidDTypes = {
        {"num", EVAL_RES_TYPE::Num},
        {"float", EVAL_RES_TYPE::Float},
        {"bool", EVAL_RES_TYPE::Bool},
        {"string", EVAL_RES_TYPE::String},
        {"Texture", EVAL_RES_TYPE::Texture},
        {"GameObject", EVAL_RES_TYPE::GameObject},
    };

    moduleSrcPath = filesystem::current_path().string();
    moduleSrcCode = nullptr;
}

void Interpreter::Executor::importPrefabsFrom(Executor* other, std::string modName) {
    for(auto &pref : other->definedPrefabs) {
        ValidDTypes.insert({modName + "_" + pref.first, EVAL_RES_TYPE::Prefab});
        importedPrefabs.insert({modName + "_" + pref.first, pref.second});
    }
}

AnyValue Interpreter::Executor::eval(shared_ptr<AST_Node> root, shared_ptr<AnyValue> returnContext, MutexPtrVec &ownedLocks, shared_ptr<SymbolTable> memTable) {
    if(ThreadStopFlag != nullptr && *ThreadStopFlag)
        return AnyValue{{}, nullptr, nullptr, EVAL_RES_TYPE::None};

    if(returnContext != nullptr && returnContext->type != EVAL_RES_TYPE::EMPTY) 
        return *returnContext;

    switch(root->type) {
        case NODE_TYPE::PROGRAM: {
            Concurrent::ThreadManager tmanager;

            InitRuntime();
            BuiltIn::assignThreadManager(&tmanager);

            auto memTableTmp = make_shared<SymbolTable>();
            for(auto& node : root.get()->children) {
                // temporary array to keep track of global variables owned by the global variable space
                MutexPtrVec ownedLocksTmp;

                try {
                    eval(node, nullptr, ownedLocksTmp, memTableTmp);
                } catch(ScribbleErr &e) {
                    if(e.line == 0 && e.col == 0)
                        throwScribbleError(node, e.msg, e.type, e.parent);
                    else
                        throw e;
                }

                // clear locks on owned global variables
                clearLocks(ownedLocksTmp);
            }

            for(auto &i : memTableTmp->values)
                GlobalMemory.push_back(i);
            
            if(StartFunction==nullptr) throwScribbleError(root, ":START: function", ERR_TYPE::MISSING_REQUIRED);
            if(UpdateFunction==nullptr) throwScribbleError(root, ":UPDATE: function", ERR_TYPE::MISSING_REQUIRED);
            
            // Initialize global flag that tells threads that the main thread is active (needs to happen before tmanager is started)
            ThreadStopFlag = make_shared<atomic<bool>>(false);
            MainThreadID = make_shared<thread::id>(this_thread::get_id());
            Utils::ContextManager autoStopCtx([]{ 
                *ThreadStopFlag=true;
                MainThreadID = nullptr;
             });

            // Start the thread manager
            tmanager.start();

            // Run start function before anything else
            auto tmpReturnCtx = make_shared<AnyValue>();
            tmpReturnCtx->type = EVAL_RES_TYPE::EMPTY;
            eval(StartFunction->children[0], tmpReturnCtx, ownedLocks, newScopeWithParent(memTable));

            // Start coroutines, if any
            vector<thread> runningCoroutines;
            for(auto &cr : CoroutineFunctions) {
                // make the return context and mem table for the coroutine
                auto routineName = cr->children[1]->tok->lexeme; // function will always have at least one modifier (coroutine), so identifier will be at position 1
                auto routineReturnCtx = make_shared<AnyValue>();
                routineReturnCtx->type = EVAL_RES_TYPE::EMPTY;
                auto routineMemTable = newScopeWithParent(memTable);

                runningCoroutines.push_back(thread([this, cr, routineName, routineReturnCtx, routineMemTable] {
                    // run the body node in the function declaration
                    try {
                        MutexPtrVec ownedLocksTmp;
                        eval(cr->children[cr->children.size()-1], routineReturnCtx, ownedLocksTmp, routineMemTable);
                    } catch(ScribbleErr &e) {
                        logErr("Coroutine '" + routineName + "' failed at [line, col] = (" + to_string(e.line+1) + ", " + to_string(e.col+1) + ")\nReason: ");
                        string emptySrc = "";
                        PrintSErrMessage(e, emptySrc);
                    }
                }));
            }

            // Init graphical window (SFML)
            Graphics::init();

            shared_ptr<ScribbleErr> err = nullptr;

            // Run main loop
            auto updateFunctionReturnCtx = make_shared<AnyValue>();
            updateFunctionReturnCtx->type = EVAL_RES_TYPE::EMPTY;
            while (updateFunctionReturnCtx->type == EVAL_RES_TYPE::EMPTY && Graphics::windowOpen()) {
                Graphics::clearScreen();

                try {
                    eval(UpdateFunction->children[0], updateFunctionReturnCtx, ownedLocks, newScopeWithParent(memTable));
                } catch(ScribbleErr &e) {
                    err = make_shared<ScribbleErr>(e);
                    break;
                }

                Graphics::pollWindow();
                BuiltIn::update(BuiltInVariables);
                Graphics::renderScreen();
            }

            // Stop coroutines
            *ThreadStopFlag = true;
            if(runningCoroutines.size() > 0) log("Stopping coroutines...");
            for(auto &t : runningCoroutines)
                t.join();

            // Stop threads
            tmanager.stop();

            if(Graphics::windowOpen()) 
                Graphics::close();

            // Only throw errors AFTER cleanup
            if(err) throw *err;
            break;
        }

        case NODE_TYPE::IMPORT_STATEMENT: {
            string oldPath = filesystem::current_path().string();
            ContextManager ([oldPath]{ filesystem::current_path(oldPath); }); // used to restore the old working directory after this file import completes
            filesystem::current_path(filesystem::path{moduleSrcPath});

            string filePath = ".";
            auto pathNode = root->children[0];
            auto nameNode = root->children[1];

            if(pathNode->type == NODE_TYPE::CHAIN) {
                for(auto &n : pathNode->children) {
                    // n is a variable reference, get the first child and it should be an identifier
                    if(n->children[0]->type != NODE_TYPE::IDENT)
                        throwScribbleError(n, "Invalid import statement", ERR_TYPE::IMPORT);

                    filePath += "/" + n->children[0]->tok->lexeme;
                }
            } else {
                // pathNode should be just a variable reference here, which doesn't have multiple children
                filePath += "/" + pathNode->children[0]->tok->lexeme;
            }

            // add the default file extension for scribble
            filePath += ".sb";

            // extract the module name
            string moduleName = nameNode->tok->lexeme;

            // check to see if this is a duplicate name
            for(auto &var : memTable->values) {
                if(var.first == moduleName)
                    throwScribbleError(root->children[1], "Module name already exists in current scope: '" + moduleName + "'", ERR_TYPE::BAD_NAME);
            }

            // check to see if we already imported this module already
            auto fileAbsolutePath = toAbsolutePath(filePath);
            auto importSearch = TemplateObjects::FileImport::importedModules.find(fileAbsolutePath);
            if(importSearch != TemplateObjects::FileImport::importedModules.end()) {
                memTable->values.push_back({
                    moduleName,
                    importSearch->second
                });
                break;
            }

            // make new imported file variable
            vector<string> importedFilesList = parentImports;   // used for circular import detection
            importedFilesList.push_back(moduleSrcPath);         // don't allow the imported file to import this current file

            shared_ptr<TemplateObjects::FileImport> importedModule;
            try {
                // load the module from the source file
                importedModule = make_shared<TemplateObjects::FileImport>(this, filePath, moduleName, importedFilesList);
                auto moduleVal = AnyValue{{1}, importedModule, nullptr, EVAL_RES_TYPE::Imported};

                // add the module value to the FileImport registry so that we don't have to import it again if another file wants to use it
                TemplateObjects::FileImport::importedModules.insert({fileAbsolutePath, moduleVal});

                // if the import succeeded, add the module to the memory table
                memTable->values.push_back({
                    moduleName,
                    moduleVal
                });
            } catch (ScribbleErr &e) {
                throwScribbleError(root, "Error when importing file", ERR_TYPE::IMPORT, make_shared<ScribbleErr>(e));
            }
            break;
        }

        case NODE_TYPE::PREFAB_DEF: {
            string name = root->children[0]->tok->lexeme;

            UserDefinedFuncMap functions;
            auto variables = newScopeWithParent(nullptr);
            auto returnCtx = make_shared<AnyValue>();
            returnCtx->type = EVAL_RES_TYPE::EMPTY;

            for(size_t i=1; i<root->children.size(); i++) {
                if(root->children[i]->type == NODE_TYPE::VARIABLE_DEF) {
                    eval(root->children[i], returnCtx, ownedLocks, variables);
                } else if(root->children[i]->type == NODE_TYPE::FUNCTION_DEF) {
                    // get name of function
                    string funcName = "";
                    for(auto &c : root->children[i]->children) {
                        if(c->type == NODE_TYPE::IDENT) {
                            funcName = c->tok->lexeme;
                            break;
                        }
                    }

                    if(functions.find(funcName) != functions.end())
                        throwScribbleError(root->children[i], "Duplicate function definition in prefab: '" + funcName + "'", ERR_TYPE::BAD_NAME);

                    functions.insert({funcName, root->children[i]});
                }
            }

            // check to see if this prefab name already exists
            if(definedPrefabs.find(name)!=definedPrefabs.end() || importedPrefabs.find(name)!=importedPrefabs.end())
                throwScribbleError(root->children[0], "Prefab '" + name + "' is already defined", ERR_TYPE::BAD_NAME);

            // add locks to the variables that require them
            for(auto &v : variables->values) {
                if(!Utils::isMatrix(v.second) && Utils::isLockable(v.second.type))
                    v.second.mu = make_shared<mutex>();
                else
                    v.second.mu = nullptr;
            }

            // register the prefab with this current module
            definedPrefabs.insert({name, {variables->values, functions}});
            ValidDTypes.insert({name, EVAL_RES_TYPE::Prefab});
            break;
        }

        case NODE_TYPE::VARIABLE_DEF: {
            vector<string> idents;
            AnyValue val;
            val.dimension = {1};
            bool arr = false;
            bool autoArr = false; // auto arrays are arrays of an undeclared size that are immediately assigned to another array

            // get the datatype from the first child
            EVAL_RES_TYPE dtype = dtypeFromIdent(*this, root->children[0]);

            // get the shape of the variable (if it is an array declaration)
            if(root->children[0]->children.size() > 0 && root->children[0]->children[0]->type == NODE_TYPE::ARR_INDEX) {
                arr = true;
                val.dimension.clear();

                if(root->children[0]->children[0]->children.size() == 0)
                    autoArr = true;

                for(auto &indexNode : root->children[0]->children[0]->children) {
                    AnyValue dim = eval(indexNode, returnContext, ownedLocks, memTable);
                    int dimVal = extractNumValue(dim, indexNode);

                    if(dimVal < 1)
                        throwScribbleError(root->children[0]->children[0], "Size must be >0", ERR_TYPE::OOB);

                    val.dimension.push_back(dimVal);
                }
            }

            // get every new variable name from the second child onwards
            size_t i=1;
            for(; i<root->children.size() && root->children[i]->type == NODE_TYPE::IDENT; i++) {
                string nextName = root->children[i]->tok->lexeme;

                if(find(idents.begin(), idents.end(), nextName) != idents.end()) {
                    throwScribbleError(root->children[i], "Cannot make multiple variables of the same name", ERR_TYPE::BAD_NAME);
                }

                // check current scope for duplicate values
                if (memTable != nullptr) {
                    for(auto &var : memTable->values) {
                        if(var.first == nextName)
                            throwScribbleError(root->children[i], "Variable name already exists in current scope: '" + nextName + "'", ERR_TYPE::BAD_NAME);
                    }
                }

                idents.push_back(nextName);
            }

            if(!arr) {
                // get the assigned value or the default vale for the new variable
                if(i < root->children.size()) {
                    // User specified a starting value, assign it to the value
                    val = eval(root->children[i], returnContext, ownedLocks, memTable);

                    // check for special cases
                    if(dtype == EVAL_RES_TYPE::Texture && val.type == EVAL_RES_TYPE::String) {
                        string path = *(string*)val.value.get();
                        val.value = defaultValueFor(dtype);
                        val.type = EVAL_RES_TYPE::Texture;
                        if(!((sf::Texture*)val.value.get())->loadFromFile(path))
                            throwScribbleError(root->children[2], "Unable to load texture from file '" + path + "'", ERR_TYPE::FILE_ERROR);
                    }
                    else
                        checkForAllowedDtype(val, {dtype}, root->children[i]);
                } 
                else {
                    // IMPORTANT: any VariableWithProperties object SHOULD NOT have a global lock. Each property will be fine-grained locked
                    bool needsLock = returnContext==nullptr && isLockable(dtype);

                    // No user specified starting value, use default (or template if it's a prefab)
                    if(dtype == EVAL_RES_TYPE::Prefab) {
                        auto dtypeIdent = root->children[0]->tok->lexeme;
                        auto prefabSearch = definedPrefabs.find(dtypeIdent);

                        // prefab search should result in the functions and variables needed to create this prefab
                        if(prefabSearch == definedPrefabs.end()) {
                            // to to see if this prefab was imported
                            prefabSearch = importedPrefabs.find(dtypeIdent);
                            if(prefabSearch == importedPrefabs.end())
                                throwScribbleError(root->children[0], "Prefab does not exist", ERR_TYPE::UNKNOWN_DTYPE);
                        }

                        val = AnyValue{{1}, make_shared<TemplateObjects::Prefab>(dtypeIdent, prefabSearch->second), nullptr, dtype};
                    }
                    else
                        val = AnyValue{{1}, defaultValueFor(dtype), needsLock ? make_shared<mutex>() : nullptr, dtype};
                }
            } else {
                // TODO: allow arrays to be assigned by literals somehow
                if(i < root->children.size()) {
                    if(autoArr) {
                        // get the assigned value or the default value for the new variable
                        val = eval(root->children[i], returnContext, ownedLocks, memTable);
                        checkForAllowedDtype(val, {dtype}, root->children[i]);
                    } else {
                        throwScribbleError(root->children[0], "Cannot assign single value to array", ERR_TYPE::BAD_ASSIGNMENT);
                    }
                }
                else if(autoArr) {
                    throwScribbleError(root->children[0], "Auto arrays must be assigned at declaration", ERR_TYPE::MISSING_ASSIGNMENT);
                }

                // create a new array of {val.dimension} dimension
                val.type = dtype;
                val.value = newArrayOfShape(val.dimension, dtype, returnContext == nullptr);
            }

            for(auto &ident : idents) {
                AnyValue tmp;
                tmp.dimension = val.dimension;
                tmp.type = val.type;
                tmp.mu = val.mu == nullptr ? nullptr : make_shared<mutex>();
                tmp.value = arr ? val.value : duplicateValue(val.type, val.value);

                memTable->values.emplace_back(pair<string, AnyValue>{ident, tmp});  // we're in regular space, add to the regular memory vector
            }
            break;
        }

        case NODE_TYPE::VARIABLE_ASSIGN: {
            // check to see if we're assigning a value to a read only variable
            if(root->children[0]->type == NODE_TYPE::BUILT_IN_VAR_REFERENCE)
                throwScribbleError(root->children[1], "Built in variables are read only", ERR_TYPE::BAD_ASSIGNMENT);

            // get reference to target variable
            AnyValue targetRef = eval(root->children[0], returnContext, ownedLocks, memTable);
            if(isMatrix(targetRef))
                throwScribbleError(root->children[1], "Cannot assign value to collection", ERR_TYPE::BAD_TYPE);
            acquireLock(targetRef.mu, ownedLocks);

            // =, +=, -=, etc
            TOK_TYPE assignOp = root->children[1]->tok->type;

            // evaluate new value
            AnyValue assignValue = eval(root->children[2], returnContext, ownedLocks, memTable);

            // assign value
            if(isPrimitive(targetRef.type) && isPrimitive(assignValue.type)) {
                double value = extractNumValue(assignValue, root->children[2]);

                switch(assignOp) {
                    case TOK_TYPE::PLUS_EQUALS:
                        value = extractNumValue(targetRef, root->children[0]) + value;
                        break;
                    case TOK_TYPE::MINUS_EQUALS:
                        value =  extractNumValue(targetRef, root->children[0]) - value;
                        break;
                    case TOK_TYPE::STAR_EQUALS:
                        value = extractNumValue(targetRef, root->children[0]) * value;
                        break;
                    case TOK_TYPE::SLASH_EQUALS:
                        value = extractNumValue(targetRef, root->children[0]) / value;
                        break;
                    default:
                        break;
                }

                castAndAssign(targetRef, value, true);
            }
            else if(targetRef.type == assignValue.type) {
                if(assignOp != TOK_TYPE::EQUALS) {
                    if(targetRef.type == EVAL_RES_TYPE::String && assignOp == TOK_TYPE::PLUS_EQUALS) {
                        // append string
                        *(string*)targetRef.value.get() += *(string*)assignValue.value.get();
                    } else {
                        throwScribbleError(root, "Invalid operation for '" + data_type_to_string(targetRef.type) + "'", ERR_TYPE::INVALID_OPERATION);
                    }
                } else {
                    // TODO: cast non-primitive and assign
                    if(targetRef.type == EVAL_RES_TYPE::String) {
                        *(string*)targetRef.value.get() = *(string*)assignValue.value.get();
                    }
                }
            }
            else if(targetRef.type == EVAL_RES_TYPE::Texture && assignValue.type == EVAL_RES_TYPE::String) {
                // Textures can only be assigned to new values through strings
                string path = *(string*)assignValue.value.get();
                if(!((sf::Texture*)targetRef.value.get())->loadFromFile(path))
                    throwScribbleError(root->children[2], "Unable to load texture from file '" + path + "'", ERR_TYPE::FILE_ERROR);
            }
            else {
                throwScribbleError(root->children[2], "Variable type '" + data_type_to_string(targetRef.type) + "' does not match '" + data_type_to_string(assignValue.type) + "'", ERR_TYPE::INVALID_ASSIGNMENT);
            }

            break;
        }

        case NODE_TYPE::BUILT_IN_VAR_REFERENCE: {
            string ident = root->tok->lexeme;

            for(auto& var : BuiltInVariables) {
                if(var.first == ident) {
                    // acquire read lock to make a duplicate value of the built in variable
                    shared_lock lk(BuiltIn::BuiltInVarMut);
                    return AnyValue{var.second.dimension, Utils::duplicateValue(var.second.type, var.second.value), nullptr, var.second.type};
                }
            }

            throwScribbleError(root, "Built in variable '" + ident + "' does not exist.", ERR_TYPE::INVALID_SYMBOL);
            break;
        }

        case NODE_TYPE::VARIABLE_REFERENCE: {
            shared_ptr<AnyValue> foundValue = nullptr;

            // function calls can represent a value, check to see if this is a function call
            if(root->children[0]->type == NODE_TYPE::FUNCTION_CALL || root->children[0]->type == NODE_TYPE::BUILT_IN_FUNCTION_CALL) {
                foundValue = make_shared<AnyValue>(eval(root->children[0], returnContext, ownedLocks, memTable));
            } else {
                // get the name of the variable to search memory for
                string ident = root->children[0]->tok->lexeme;
                auto memTablePtr = memTable;

                // start from the local scope and keep moving through memory until we've exhausted all scopes or we found the variable
                while(memTablePtr != nullptr && foundValue == nullptr) {
                    for(auto &var : memTablePtr->values) {
                        if(var.first == ident) {
                            foundValue = make_shared<AnyValue>(var.second);
                            break;
                        }
                    }

                    // nothing found here, move up a scope
                    memTablePtr = memTablePtr->parent;
                }

                if(foundValue == nullptr) {
                    // search global memory
                    for(size_t i=0; i<GlobalMemory.size(); i++) {
                        if(GlobalMemory[i].first == ident) {
                            foundValue = make_shared<AnyValue>(GlobalMemory[i].second);
                            break;
                        }
                    }
                } 
                
                if(foundValue == nullptr)
                    throwScribbleError(root->children[0], "Variable '" + ident + "' not found.", ERR_TYPE::INVALID_SYMBOL);
            }

            // TODO: figure out what could possibly cause this error to be triggered
            if(foundValue == nullptr) break;

            // index variable if one is provided
            if(root->children.size() > 1 && root->children[1]->type == NODE_TYPE::ARR_INDEX) {
                try {
                    indexVariable(*this, foundValue.get(), root->children[1].get(), ownedLocks, memTable);
                } catch(ScribbleErr &e) {
                    throwScribbleError(root->children[0], e.msg, e.type);
                }
            }

            if(foundValue != nullptr)
                acquireLock(foundValue->mu, ownedLocks);

            if(foundValue != nullptr)
                return *foundValue;

            break;
        }

        case NODE_TYPE::CHAIN: {
            // Evaluate first node in the chain
            AnyValue tmp = eval(root->children[0], returnContext, ownedLocks, memTable);

            for(size_t i=1; i < root->children.size(); i++) {
                // in order for the next node in the chain to access something in tmp, tmp must be something that can be accessed via `.`
                try {
                    checkForAllowedDtype(tmp, {EVAL_RES_TYPE::GameObject, EVAL_RES_TYPE::Prefab, EVAL_RES_TYPE::Imported}, root->children[i]);
                } catch(ScribbleErr &e) {
                    // catch error and throw new one with better error message and type
                    throwScribbleError(root->children[i-1], "Value has no fields to access", ERR_TYPE::BAD_TYPE);
                }

                TemplateObjects::VariableWithProperties* casted = (TemplateObjects::VariableWithProperties*)tmp.value.get();
                auto varRef = root->children[i];
                if(varRef->children[0]->type == NODE_TYPE::FUNCTION_CALL) {
                    // next item in the chain is a function call
                    auto funCall = varRef->children[0];

                    vector<AnyValue> args;
                    if(funCall->children.size() > 1) {
                        for(auto &a : funCall->children[1]->children) {
                            args.emplace_back(eval(a, returnContext, ownedLocks, memTable));
                        }
                    }

                    // clearing all owned locks before entering the function.
                    // the function itself will be responsible for locking values
                    clearLocks(ownedLocks);

                    // First child of a function call is an identifier node with the name of the function
                    try {
                        tmp = casted->CallFunction(*this, funCall->children[0]->tok->lexeme, args);
                    } catch (ScribbleErr &e) {
                        // throw error with parent if something wrong happened within the function and without parent if something's wrong with the function call itself
                        if(e.type == ERR_TYPE::INVALID_FUN_CALL)
                            throwScribbleError(funCall->children[0], e.msg, e.type, nullptr);
                        else
                            throwScribbleError(funCall->children[0], "Error in function", e.type, make_shared<ScribbleErr>(e));
                    }
                }
                else if(varRef->children[0]->type == NODE_TYPE::IDENT) {
                    // next item is a variable
                    try {
                        tmp = casted->GetValue(*this, varRef->children[0]->tok->lexeme);
                    } catch (ScribbleErr &e) {
                        throwScribbleError(varRef->children[0], e.msg, e.type);
                    }
                }

                // Check for variable index
                if(varRef->children.size() > 1 && varRef->children[1]->type == NODE_TYPE::ARR_INDEX) {
                    try {
                        indexVariable(*this, &tmp, root->children[1].get(), ownedLocks, memTable);
                    } catch(ScribbleErr &e) {
                        throwScribbleError(root->children[0], e.msg, e.type);
                    }
                }
            }

            acquireLock(tmp.mu, ownedLocks);

            return tmp;
        }

        case NODE_TYPE::START_FUNC:
            if(mainModulePtr == this)
                StartFunction = root;
            break;

        case NODE_TYPE::UPDATE_FUNC:
            if(mainModulePtr == this)
                UpdateFunction = root;
            break;

        case NODE_TYPE::BODY:
            for(auto& node : root->children) {
                if(returnContext != nullptr && returnContext->type != EVAL_RES_TYPE::EMPTY)
                    return *returnContext;

                if(ThreadStopFlag != nullptr && *ThreadStopFlag)
                    return AnyValue{{}, nullptr, nullptr, EVAL_RES_TYPE::None};

                MutexPtrVec ownedLocksTmp;
                try {
                    eval(node, returnContext, ownedLocksTmp, memTable);
                } catch(ScribbleErr &e) {
                    clearLocks(ownedLocksTmp);
                    throw e;
                }

                // clear locks on any global variables claimed by this line
                clearLocks(ownedLocksTmp);
            }
            break;

        case NODE_TYPE::BRANCH:
            for(auto& b : root->children) {
                switch(b->type) {
                    case NODE_TYPE::BRANCH_IF:
                    case NODE_TYPE::BRANCH_ELSE_IF: {
                        // make a new owned variables array since this evaluation is considered a "separate" line
                        MutexPtrVec ownedLocksTmp;
                        AnyValue e = eval(b->children[0], returnContext, ownedLocksTmp, memTable);
                        double t = extractNumValue(e, b->children[0]);

                        // unlock since we no longer own the variables
                        clearLocks(ownedLocksTmp);

                        if(t != 0) {
                            // execute body of the branch
                            eval(b->children[1], returnContext, ownedLocksTmp, newScopeWithParent(memTable));
                            return AnyValue{};
                        }
                        
                        break;
                    }
                    case NODE_TYPE::BRANCH_ELSE:
                        eval(b->children[0], returnContext, ownedLocks, newScopeWithParent(memTable));
                        return AnyValue{};
                    default:
                        log("Interpreter: Unexpected node in branch -> '" + AST_node_type_to_string(b->type) + "'");
                        return AnyValue{};
                }
            }
            break;

        case NODE_TYPE::LOOP_REPEAT: {
            // evaluate the number of times that we need to loop
            AnyValue v = eval(root->children[0], returnContext, ownedLocks, memTable);
            size_t times = (size_t)max(0.0, extractNumValue(v, root->children[0]));
            clearLocks(ownedLocks);

            auto functionScope = newScopeWithParent(memTable);

            // check if the program has a declaration for a counter variable
            size_t childIndex = 1;
            shared_ptr<SCRIBBLE_NUM_REP> counterVar = nullptr;

            if(root->children.size() > 2) {
                string counterName = root->children[childIndex++]->tok->lexeme;
                counterVar = make_shared<SCRIBBLE_NUM_REP>(0);

                // add the counter variable to the function scope
                functionScope->values.push_back({
                    counterName, 
                    AnyValue{ {1}, counterVar, nullptr, EVAL_RES_TYPE::Num }
                });
            }

            // evaluate body of statement in a for loop
            for(size_t i=0; i<times; i++) {
                eval(root->children[childIndex], returnContext, ownedLocks, functionScope);

                // if a counter variable was declared, auto increment it here
                if(counterVar != nullptr)
                    *counterVar += 1;

                // check to see if return was called within the loop or if the main thread has stopped
                if(returnContext != nullptr && returnContext->type != EVAL_RES_TYPE::EMPTY) break;
                if(ThreadStopFlag != nullptr && *ThreadStopFlag) break;
            }
            break;
        }

        case NODE_TYPE::LOOP_WHILE: {
            auto ownedVariables = make_shared<vector<size_t>>();

            // eval conditional and clear all locked global variables after
            AnyValue v = eval(root->children[0], returnContext, ownedLocks, memTable);

            while(extractNumValue(v, root->children[0]) != 0) {
                clearLocks(ownedLocks);

                // evaluate body of the loop
                eval(root->children[1], returnContext, ownedLocks, newScopeWithParent(memTable));

                // check to see if return was called within the loop or if the main thread has stopped
                if(returnContext != nullptr && returnContext->type != EVAL_RES_TYPE::EMPTY) break;
                if(ThreadStopFlag != nullptr && *ThreadStopFlag) break;

                // eval conditional and clear all locked global variables after
                v = eval(root->children[0], returnContext, ownedLocks, memTable);
            }
            break;
        }

        case NODE_TYPE::FUNCTION_DEF: {
            vector<string> modifiers;
            size_t identIndex = 0;
            if(root->children[0]->type == NODE_TYPE::FUNCTION_MODIFIER) {
                identIndex = 1;
                for(auto &mod : root->children[0]->children)
                    modifiers.push_back(mod->tok->lexeme);
            }

            string ident = root->children[identIndex]->tok->lexeme;

            if(Functions.find(ident) != Functions.end())
                throwScribbleError(root->children[0], "Function name already exists", ERR_TYPE::BAD_NAME);

            if(find(modifiers.begin(), modifiers.end(), COROUTINE_MODIFIER) != modifiers.end())
                CoroutineFunctions.push_back(root);
            else
                Functions.insert({ident, root});
            break;
        }

        case NODE_TYPE::FUNCTION_CALL: {
            string ident = root->children[0]->tok->lexeme;

            // attempt to find the function being called
            auto search = Functions.find(ident);
            if(search == Functions.end())
                throwScribbleError(root->children[0], "Function not defined", ERR_TYPE::INVALID_FUN_CALL);
            auto funPtr = search->second;

            // evaluate args
            vector<AnyValue> args;
            if(root->children.size() > 1) {
                for(auto &a : root->children[1]->children) {
                    args.emplace_back(eval(a, returnContext, ownedLocks, memTable));
                }
            }

            // get parameter names and types
            auto params = getFuncParamsFromNode(*this, funPtr);

            // create stack / scope
            auto funMemTable = createMemTableFromArgs(root, params, args);

            // free locks on all variables now that the stack has been created
            clearLocks(ownedLocks);

            // evaluate function call
            auto funcReturnCtx = make_shared<AnyValue>();
            funcReturnCtx->type = EVAL_RES_TYPE::EMPTY;

            try {
                eval(funPtr->children[funPtr->children.size()-1], funcReturnCtx, ownedLocks, funMemTable);
            } catch (ScribbleErr &e) {
                throwScribbleError(root->children[0], "Error in called function", e.type, make_shared<ScribbleErr>(e));
            }

            // return value if value returned
            if(funcReturnCtx != nullptr && funcReturnCtx->type != EVAL_RES_TYPE::EMPTY)
                return *funcReturnCtx;

            break;
        }

        case NODE_TYPE::BUILT_IN_FUNCTION_CALL: {
            // get identifier
            string ident = root->children[0]->tok->lexeme;

            if(ident == ASYNC_FUNC_NAME && this != mainModulePtr)
                throwScribbleError(root, "Async calls from imported module are not allowed!", ERR_TYPE::INVALID_FUN_CALL);

            // evaluate args
            vector<AnyValue> args;
            if(root->children.size() > 1) {
                for(auto &a : root->children[1]->children) {
                    args.emplace_back(eval(a, returnContext, ownedLocks, memTable));
                }
            }

            // find target function
            auto search = BuiltInFunctions.find(ident);
            if(search == BuiltInFunctions.end())
                throwScribbleError(root->children[0], "Built in function does not exist", ERR_TYPE::INVALID_FUN_CALL);

            // call dat function
            try {
                return search->second(args);
            } catch(ScribbleErr &e) {
                throwScribbleError(root->children[0], e.msg, e.type);
            }
            break;
        }

        case NODE_TYPE::RETURN_STATEMENT:
            if(root->children.size() > 0)
                *returnContext = eval(root->children[0], returnContext, ownedLocks, memTable);
            else
                returnContext->type = EVAL_RES_TYPE::None;
            break;

        case NODE_TYPE::EXP_ORL: {
            bool res = false;

            // a bit weird here, but we do this to allow for short circuiting when the first value is true
            AnyValue one = eval(root->children[0], returnContext, ownedLocks, memTable);
            if(extractNumValue(one, root->children[0])) {
                res = true;
            }
            else {
                AnyValue two = eval(root->children[1], returnContext, ownedLocks, memTable);
                if(extractNumValue(two, root->children[1]))
                    res = true;
            }

            return AnyValue{{1}, make_shared<bool>(res), nullptr, EVAL_RES_TYPE::Bool};
        }

        case NODE_TYPE::EXP_ANDL: {
            bool res = false;

            // a bit weird here, but we do this to allow for short circuiting when the first value is false
            AnyValue one = eval(root->children[0], returnContext, ownedLocks, memTable);
            if(extractNumValue(one, root->children[0])) {
                AnyValue two = eval(root->children[1], returnContext, ownedLocks, memTable);
                if(extractNumValue(two, root->children[1]))
                    res = true;
            }

            return AnyValue{{1}, make_shared<bool>(res), nullptr, EVAL_RES_TYPE::Bool};
        }

        case NODE_TYPE::EXP_OR: {
            AnyValue one = eval(root->children[0], returnContext, ownedLocks, memTable);
            AnyValue two = eval(root->children[1], returnContext, ownedLocks, memTable);
            checkForAllowedDtype(one, {EVAL_RES_TYPE::Num}, root->children[0]);
            checkForAllowedDtype(two, {EVAL_RES_TYPE::Num}, root->children[1]);
            SCRIBBLE_NUM_REP res = *(SCRIBBLE_NUM_REP*)one.value.get() | *(SCRIBBLE_NUM_REP*)two.value.get();

            return AnyValue{{1}, make_shared<SCRIBBLE_NUM_REP>(res), nullptr, EVAL_RES_TYPE::Num};
        }

        case NODE_TYPE::EXP_XOR: {
            AnyValue one = eval(root->children[0], returnContext, ownedLocks, memTable);
            AnyValue two = eval(root->children[1], returnContext, ownedLocks, memTable);
            checkForAllowedDtype(one, {EVAL_RES_TYPE::Num}, root->children[0]);
            checkForAllowedDtype(two, {EVAL_RES_TYPE::Num}, root->children[1]);
            SCRIBBLE_NUM_REP res = *(SCRIBBLE_NUM_REP*)one.value.get() ^ *(SCRIBBLE_NUM_REP*)two.value.get();

            return AnyValue{{1}, make_shared<SCRIBBLE_NUM_REP>(res), nullptr, EVAL_RES_TYPE::Num};
        }

        case NODE_TYPE::EXP_AND: {
            AnyValue one = eval(root->children[0], returnContext, ownedLocks, memTable);
            AnyValue two = eval(root->children[1], returnContext, ownedLocks, memTable);
            checkForAllowedDtype(one, {EVAL_RES_TYPE::Num}, root->children[0]);
            checkForAllowedDtype(two, {EVAL_RES_TYPE::Num}, root->children[1]);
            SCRIBBLE_NUM_REP res = *(SCRIBBLE_NUM_REP*)one.value.get() & *(SCRIBBLE_NUM_REP*)two.value.get();

            return AnyValue{{1}, make_shared<SCRIBBLE_NUM_REP>(res), nullptr, EVAL_RES_TYPE::Num};
        }

        case NODE_TYPE::EXP_EQ: {
            AnyValue one = eval(root->children[0], returnContext, ownedLocks, memTable);
            AnyValue two = eval(root->children[1], returnContext, ownedLocks, memTable);
            bool res = false;

            if(root->tok->type == TOK_TYPE::CMP_EQUALS) {
                if(one.type == EVAL_RES_TYPE::String && two.type == EVAL_RES_TYPE::String)
                    res = *(string*)one.value.get() == *(string*)two.value.get();
                else
                    res = extractNumValue(one, root->children[0]) == extractNumValue(two, root->children[1]);
            }
            else if(root->tok->type == TOK_TYPE::CMP_NOT_EQUALS) {
                if(one.type == EVAL_RES_TYPE::String && two.type == EVAL_RES_TYPE::String)
                    res = *(string*)one.value.get() != *(string*)two.value.get();
                else
                    res = extractNumValue(one, root->children[0]) != extractNumValue(two, root->children[1]);
            }
            else
                throwScribbleError(root, "EQ symbol not found", ERR_TYPE::INVALID_SYMBOL);

            return AnyValue{{1}, make_shared<bool>(res), nullptr, EVAL_RES_TYPE::Bool};
        }

        case NODE_TYPE::EXP_CMP: {
            AnyValue one = eval(root->children[0], returnContext, ownedLocks, memTable);
            AnyValue two = eval(root->children[1], returnContext, ownedLocks, memTable);
            bool res = false;

            switch(root->tok->type) {
                case TOK_TYPE::GREATER_THAN:
                    res = extractNumValue(one, root->children[0]) > extractNumValue(two, root->children[1]);
                    break;
                case TOK_TYPE::GREATER_THAN_EQUAL:
                    res = extractNumValue(one, root->children[0]) >= extractNumValue(two, root->children[1]);
                    break;
                case TOK_TYPE::LESS_THAN:
                    res = extractNumValue(one, root->children[0]) < extractNumValue(two, root->children[1]);
                    break;
                case TOK_TYPE::LESS_THAN_EQUAL:
                    res = extractNumValue(one, root->children[0]) <= extractNumValue(two, root->children[1]);
                    break;
                case TOK_TYPE::CMP_EQUALS:
                    res = extractNumValue(one, root->children[0]) == extractNumValue(two, root->children[1]);
                    break;
                case TOK_TYPE::CMP_NOT_EQUALS:
                    res = extractNumValue(one, root->children[0]) != extractNumValue(two, root->children[1]);
                    break;
                default:
                    throwScribbleError(root, "CMP symbol not found", ERR_TYPE::INVALID_SYMBOL);
                    break;
            }

            return AnyValue{{1}, make_shared<bool>(res), nullptr, EVAL_RES_TYPE::Bool};
        }

        case NODE_TYPE::EXP_SHFT: {
            AnyValue one = eval(root->children[0], returnContext, ownedLocks, memTable);
            AnyValue two = eval(root->children[1], returnContext, ownedLocks, memTable);
            checkForAllowedDtype(one, {EVAL_RES_TYPE::Num}, root->children[0]);
            checkForAllowedDtype(two, {EVAL_RES_TYPE::Num}, root->children[1]);
            SCRIBBLE_NUM_REP res = 0;

            if(root->tok->type == TOK_TYPE::SHIFT_LEFT)
                res = *(SCRIBBLE_NUM_REP*)one.value.get() << *(SCRIBBLE_NUM_REP*)two.value.get();
            else
                res = *(SCRIBBLE_NUM_REP*)one.value.get() >> *(SCRIBBLE_NUM_REP*)two.value.get();

            return AnyValue{{1}, make_shared<SCRIBBLE_NUM_REP>(res), nullptr, EVAL_RES_TYPE::Num};
        }

        case NODE_TYPE::EXP_ADD: {
            AnyValue one = eval(root->children[0], returnContext, ownedLocks, memTable);
            AnyValue two = eval(root->children[1], returnContext, ownedLocks, memTable);

            if(one.type == EVAL_RES_TYPE::String || two.type == EVAL_RES_TYPE::String) {
                if(root->tok->type == TOK_TYPE::MINUS)
                    throwScribbleError(root, "Cannot subtract strings", ERR_TYPE::INVALID_OPERATION);

                string res = "";
                for(auto &t : {one, two}) {
                    if(t.dimension.size() != 1 || t.dimension[0] != 1)
                        throwScribbleError(root, "Cannot convert collection to string", ERR_TYPE::BAD_TYPE);

                    switch(t.type) {
                        case EVAL_RES_TYPE::String:
                            res += *(string*)t.value.get();
                            break;
                        case EVAL_RES_TYPE::Num:
                            res += to_string(*(SCRIBBLE_NUM_REP*)t.value.get());
                            break;
                        case EVAL_RES_TYPE::Float:
                            res += to_string(*(SCRIBBLE_FLOAT_REP*)t.value.get());
                            break;
                        case EVAL_RES_TYPE::Bool:
                            res += *(bool*)t.value.get() ? "true" : "false";
                            break;
                        default:
                            throwScribbleError(root, "Unexpected type when combining strings", ERR_TYPE::BAD_TYPE);
                            break;
                    }
                }

                return AnyValue{{1}, make_shared<string>(res), nullptr, EVAL_RES_TYPE::String};
            }

            double res;
            if(root->tok->type == TOK_TYPE::PLUS)
                res = extractNumValue(one, root) + extractNumValue(two, root);
            else
                res = extractNumValue(one, root) - extractNumValue(two, root);

            auto casted = castNumValue(res, one.type, two.type);
            return AnyValue{{1}, casted.first, nullptr, casted.second};
        }

        case NODE_TYPE::EXP_MULT: {
            AnyValue one = eval(root->children[0], returnContext, ownedLocks, memTable);
            AnyValue two = eval(root->children[1], returnContext, ownedLocks, memTable);
            double res = 0;

            if(root->tok->lexeme == "*")
                res = extractNumValue(one, root->children[0]) * extractNumValue(two, root->children[1]);
            else if(root->tok->lexeme == "/")
                res = extractNumValue(one, root->children[0]) / extractNumValue(two, root->children[1]);
            else if(root->tok->lexeme == "%")
                res = (SCRIBBLE_NUM_REP)extractNumValue(one, root->children[0]) % (SCRIBBLE_NUM_REP)extractNumValue(two, root->children[1]);

            auto casted = castNumValue(res, one.type, two.type);
            return AnyValue{{1}, casted.first, nullptr, casted.second};
        }

        case NODE_TYPE::EXP_POW: {
            AnyValue baseVal = eval(root->children[0], returnContext, ownedLocks, memTable);
            AnyValue powVal = eval(root->children[1], returnContext, ownedLocks, memTable);
            double res = pow(
                extractNumValue(baseVal, root->children[0]),
                extractNumValue(powVal, root->children[1])
            );

            auto casted = castNumValue(res, baseVal.type, powVal.type);
            return AnyValue{{1}, casted.first, nullptr, casted.second};
        }

        case NODE_TYPE::EXP_NOT: {
            AnyValue val = eval(root->children[0], returnContext, ownedLocks, memTable);
            double extracted = extractNumValue(val, root->children[0]);
            return AnyValue{{1}, make_shared<bool>(!extracted), nullptr, EVAL_RES_TYPE::Bool};
        }

        case NODE_TYPE::EXP_PRIMARY:
            //convert node to AnyValue
            switch(root->tok->type) {
                case TOK_TYPE::INT_LITERAL:
                    return AnyValue{{1}, make_shared<SCRIBBLE_NUM_REP>(stoi(root->tok->lexeme)), nullptr, EVAL_RES_TYPE::Num};
                case TOK_TYPE::FLOAT_LITERAL:
                    return AnyValue{{1}, make_shared<SCRIBBLE_FLOAT_REP>(stof(root->tok->lexeme)), nullptr, EVAL_RES_TYPE::Float};
                case TOK_TYPE::TRUE:
                    return AnyValue{{1}, make_shared<bool>(true), nullptr, EVAL_RES_TYPE::Bool};
                case TOK_TYPE::FALSE:
                    return AnyValue{{1}, make_shared<bool>(false), nullptr, EVAL_RES_TYPE::Bool};
                case TOK_TYPE::STRING_LITERAL:
                    return AnyValue{{1}, make_shared<string>(root->tok->lexeme), nullptr, EVAL_RES_TYPE::String};
                default:
                    throwScribbleError(root, "Expression primary not recognized", ERR_TYPE::UNEXPECTED_TOKEN);
            }
            break;

        default:
            log("Unexpected AST node reached: " + AST_node_type_to_string(root->type));
    }

    return AnyValue{{}, nullptr, nullptr, EVAL_RES_TYPE::None};
}

// Helper functions -----------------------------------------------------------------------------

shared_ptr<SymbolTable> newScopeWithParent(shared_ptr<SymbolTable> parent) {
    auto child = make_shared<SymbolTable>();
    child->parent = parent;
    return child;
}

void clearLocks(MutexPtrVec &locks) {
    for(auto &l : locks)
        l->unlock();
    locks.clear();
}

void acquireLock(shared_ptr<mutex> mu, MutexPtrVec &locks) {
    // figure out if we need to lock anything
    // check if this variable is even protected (could be something like a gameobject or sprite that doesn't have a global lock)
    if(mu != nullptr) {
        // check if we already own this global variable (prevent deadlock when locking)
        if(find(locks.begin(), locks.end(), mu) == locks.end()) {
            // we do not own this already, time to lock it down
            mu->lock();
            locks.push_back(mu);
        }
    }
}