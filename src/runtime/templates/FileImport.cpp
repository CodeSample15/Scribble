#include <fstream>

#include "runtime/templates.hpp"
#include "utils/helpers.hpp"
#include "lex.hpp"
#include "parse.hpp"
#include "err.hpp"

using namespace std;
using namespace Interpreter;

unordered_map<string, AnyValue> TemplateObjects::FileImport::importedModules;

TemplateObjects::FileImport::FileImport(Executor* parentModule, string srcFilePath, string moduleName, vector<string> &importedFiles) {
    ifstream f;
    f.open(srcFilePath);
    if(!f.is_open()) 
        throw ScribbleErr {0, 0, "Cannot find file to import: " + srcFilePath, ERR_TYPE::FILE_ERROR};

    //read from source file
    string tmp = "", src = "";
    while(getline(f, tmp)) {
        src += tmp + "\n";
    }
    f.close();

    // lex
    vector<Token> tokens = lex(src);
    lex_strip(tokens);

    // parse
    Nibbler nibbler(&tokens);
    AST_Node AST = parse_program(nibbler).second;

    // collect and throw any errors detected by the parsing process
    auto errs = nibbler.getErrs();
    if(errs.size() != 0) {
        for(size_t i=0; i<errs.size(); i++) {
            PrintSErrMessage(errs[i], src);

            if(i == errs.size()-1)
                throw errs[i];
        }
    }

    // set the working directory to where this current source file is so that each file can import from it's own relative path
    filesystem::current_path(filesystem::path{srcFilePath}.remove_filename());

    // create a new executor and assign the module name
    executor = Interpreter::Executor();
    executor.moduleSrcPath = (filesystem::current_path() / filesystem::path{srcFilePath}.filename()).string();
    executor.moduleSrcCode = make_shared<string>(src);

    // check to see if this is a circular import
    if(find(importedFiles.begin(), importedFiles.end(), executor.moduleSrcPath) != importedFiles.end())
        throw ScribbleErr{0,0,"Circular import detected",ERR_TYPE::IMPORT};
    importedFiles.push_back(executor.moduleSrcPath);
    executor.parentImports = importedFiles;
    
    // execute the file to collect the functions and global variables
    auto memTableTmp = make_shared<Interpreter::SymbolTable>();
    try { // this outer try is to catch any internal error when loading and append the executor source code to it
        for(auto& node : AST.children) {
            MutexPtrVec ownedLocksTmp;
            try {
                executor.eval(node, nullptr, ownedLocksTmp, memTableTmp);
            } catch(ScribbleErr &e) {
                if(e.line == 0 && e.col == 0)
                    Utils::throwScribbleError(node, e.msg, e.type, e.parent);
                else
                    throw e;
            }
        }
    } catch (ScribbleErr &e) {
        throw ScribbleErr{e.line, e.col, e.msg, e.type, e.parent, executor.moduleSrcCode};
    }
    
    // move variables from temp symbol table to module global memory
    for(auto &i : memTableTmp->values) {
        executor.GlobalMemory.push_back(i);
    }

    // everything succeeded, import prefabs
    parentModule->importPrefabsFrom(&executor, moduleName);
}

AnyValue TemplateObjects::FileImport::CallFunction(Executor &e, std::string name, std::vector<AnyValue> args) {
    auto funcSearch = executor.Functions.find(name);
    if(funcSearch == executor.Functions.end()) 
        throw ScribbleErr{0,0, "Function '" + name + "' doesn't exist", ERR_TYPE::INVALID_FUN_CALL};
    auto funPtr = funcSearch->second;

    // prep the environment
    auto params = Utils::getFuncParamsFromNode(e, funPtr);
    auto funMemTable = Utils::createMemTableFromArgs(nullptr, params, args);

    // create the function return context
    auto funcReturnCtx = make_shared<AnyValue>();
    funcReturnCtx->type = EVAL_RES_TYPE::EMPTY;

    // execute the function body
    MutexPtrVec ownedLocksTmp;
    try {
        executor.eval(funPtr->children[funPtr->children.size()-1], funcReturnCtx, ownedLocksTmp, funMemTable);
    } catch (ScribbleErr &e) {
        throw ScribbleErr{e.line, e.col, e.msg, e.type, e.parent, executor.moduleSrcCode};
    }

    // we need to return the value stored in the return context since the eval statement above runs a body. Bodies don't return anything, but they do set the
    // return context if `return` is called.
    return *funcReturnCtx;
}

AnyValue TemplateObjects::FileImport::GetValue(Executor&, std::string name) {
    for(auto &[searchName, val]: executor.GlobalMemory) {
        if(searchName == name) return val;
    }

    throw ScribbleErr{0, 0, "Module does not contain variable '" + name + "'", ERR_TYPE::INVALID_SYMBOL};
    return AnyValue{};
}

shared_ptr<AST_Node> TemplateObjects::FileImport::getFunction(string name) {
    auto funcSearch = executor.Functions.find(name);
    if(funcSearch == executor.Functions.end()) 
        throw ScribbleErr{0,0, "Function '" + name + "' doesn't exist", ERR_TYPE::INVALID_FUN_CALL};
    return funcSearch->second;
}

Interpreter::Executor* TemplateObjects::FileImport::getExecutor() {
    return &executor;
}