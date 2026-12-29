#include <fstream>

#include "runtime/templates.hpp"
#include "utils/helpers.hpp"
#include "lex.hpp"
#include "parse.hpp"
#include "err.hpp"

using namespace std;
using namespace Interpreter;

TemplateObjects::FileImport::FileImport(Executor* parentModule, string srcFilePath, string moduleName, vector<string> &importedFiles) {
    if(find(importedFiles.begin(), importedFiles.end(), srcFilePath) != importedFiles.end())
        throw ScribbleErr{0,0,"Circular import detected",ERR_TYPE::IMPORT};
    importedFiles.push_back(srcFilePath);

    ifstream f;
    f.open(srcFilePath);
    if(!f.is_open()) 
        throw ScribbleErr {0, 0, "Unable to open file: " + srcFilePath, ERR_TYPE::FILE_ERROR};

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

    // create a new executor and assign the module name
    executor = Interpreter::Executor(moduleName);

    // execute the file to collect the functions and global variables
    auto memTableTmp = make_shared<Interpreter::SymbolTable>();
    for(auto& node : AST.children) {
        MutexPtrVec ownedLocksTmp;
        try {
            executor.eval(node, nullptr, ownedLocksTmp, memTableTmp);
        } catch(ScribbleErr &e) {
            if(e.line == 0 && e.col == 0)
                Utils::throwScribbleError(node, e.msg, e.type);
            else
                throw e;
        }
    }
    
    // move variables from temp symbol table to module global memory
    for(auto &i : memTableTmp->values) {
        executor.GlobalMemory.push_back(i);
    }

}

AnyValue TemplateObjects::FileImport::CallFunction(Executor &e, std::string name, std::vector<AnyValue> args) {
    return AnyValue{};
}

AnyValue TemplateObjects::FileImport::GetValue(Executor &e, std::string name) {
    return AnyValue{};
}