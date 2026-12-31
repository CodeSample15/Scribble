#include <iostream>
#include "err.hpp"

using namespace std;

string errmsg(ERR_TYPE t);
string get_line_from_source(string &source, size_t line_num);

void PrintSErrMessage(ScribbleErr e, string &source) {
    cout << "----------- Scribble error -----------" << endl;
    while(true) {
        string col_spacing = "";
        for(size_t i=0; i<e.col + to_string(e.line+1).size(); i++) col_spacing += ' ';

        cout << endl;
        cout << "  " << e.line+1 << ": " << get_line_from_source(e.src==nullptr ? source : *e.src, e.line) << endl;
        cout << "    " << col_spacing << "^" << endl;
        cout << "  " << errmsg(e.type) << endl;
        if(e.msg.size()!=0)
            cout << "    " << e.msg << endl;
        cout << "--------------------------------------" << endl;
        if(e.parent == nullptr)
            break;
        e = *e.parent.get();
    };
}

string errmsg(ERR_TYPE t) {
    switch(t) {
        case ERR_TYPE::UNIMPLEMENTED:
            return "NOT IMPLEMENTED";
        case ERR_TYPE::UNKNOWN_CHARACTER:
            return "Uknown character in source";
        case ERR_TYPE::UNCLOSED_QUOTE:
            return "Expected closing quote";
        case ERR_TYPE::UNRECOGNIZED_PATTERN:
            return "Unrecognized pattern in source code";
        case ERR_TYPE::EXPECTED:
            return "Expected:";
        case ERR_TYPE::EOT:
            return "End of token list";
        case ERR_TYPE::BAD_TYPE:
            return "Bad type";
        case ERR_TYPE::BAD_ASSIGNMENT:
            return "Bad value assignment";
        case ERR_TYPE::MISSING_REQUIRED:
            return "Missing required function";
        case ERR_TYPE::MISSING_ASSIGNMENT:
            return "Missing a required assignment";
        case ERR_TYPE::UNEXPECTED_TOKEN:
            return "Encountered an unexpected token";
        case ERR_TYPE::INVALID_FUN_CALL:
            return "Invalid call to function";
        case ERR_TYPE::UNKNOWN_DTYPE:
            return "Encountered unknown data type";
        case ERR_TYPE::INVALID_ASSIGNMENT:
            return "Invalid value assignment";
        case ERR_TYPE::INVALID_SYMBOL:
            return "Invalid symbol";
        case ERR_TYPE::INVALID_OPERATION:
            return "Invalid operation";
        case ERR_TYPE::BAD_NAME:
            return "Bad name for value";
        case ERR_TYPE::OOB:
            return "Out of bounds";
        case ERR_TYPE::FILE_ERROR:
            return "File error";
        case ERR_TYPE::IMPORT:
            return "Import error";
        case ERR_TYPE::ILLEGAL_CALL:
            return "Illegal function call";
        default:
            return "Unimplemented Error Message";
    }
}

string get_line_from_source(string &source, size_t line_num) {
    string::iterator it = source.begin();

    //find start of the line in the source
    size_t curr_line = 0;
    while(it < source.end()) {
        if(curr_line==line_num) break;
        if(*(it++) == '\n') curr_line++;
    }

    if(it >= source.end()) return "";

    string res = "";
    while(it < source.end() && *it != '\n') {
        res += *(it++);
    }

    return res;
}