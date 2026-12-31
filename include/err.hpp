#pragma once

#include <string>
#include <memory>

typedef enum {
    // general errors
    UNIMPLEMENTED,

    // lexer errors
    UNKNOWN_CHARACTER,
    UNCLOSED_QUOTE,
    UNRECOGNIZED_PATTERN,

    // parser errors
    EXPECTED,
    EOT, // end of tokens

    // runtime errors
    BAD_TYPE,           // unexpected type
    BAD_ASSIGNMENT,     // bad value assignment to a variable
    MISSING_REQUIRED,   // missing a required function
    MISSING_ASSIGNMENT, // missing a required assignment
    UNEXPECTED_TOKEN,   // unexpected token
    INVALID_FUN_CALL,   // invalid function call
    UNKNOWN_DTYPE,      // unknown dtype referenced
    INVALID_ASSIGNMENT, // invalid value assignment
    INVALID_SYMBOL,     // symbol not found
    INVALID_OPERATION,  // invalid operation
    BAD_NAME,           // bad name for value
    OOB,                // out of bounds
    FILE_ERROR,         // file error (unable to open, bad path, etc)
    IMPORT,             // error when importing file
    ILLEGAL_CALL        // call to a function that isn't supposed to happen
} ERR_TYPE;

/*
    This struct can get thrown by the lexer, parser, or runner to signal an unrecoverable error
    was encountered by the program.
    Line, Col, Type 
*/
struct ScribbleErr {
    size_t line;
    size_t col;
    std::string msg;
    ERR_TYPE type;

    std::shared_ptr<ScribbleErr> parent=nullptr;
    std::shared_ptr<std::string> src=nullptr;
};

void PrintSErrMessage(ScribbleErr err, std::string &source);