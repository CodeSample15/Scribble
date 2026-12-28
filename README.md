# Scribble

Make really simple games through a language that's built for that very purpose. 

## Purpose and goals

Scribble's aim is to be similar to its precursor [Squiggly](https://github.com/CodeSample15/Squiggly) while being faster, more robust, and easier to develop. 

There are countless ways to develop video games and graphical applications. However, there's a few issues I have with modern methods that I aim to fix with Scribble:

 - Most languages require you to find libraries to create a graphical interface and input manager for their application. This can lead to version issues, annoying linker errors, and confusion for first time developers.
    - Scribble comes with built in features to handle this, making it so that the user can immediately focus on what goes on the screen, not how it does so.
 - Distributing applications
    - Scribble will aim to run code on as many platforms as possible... including web. This means that users can write code for one device and safely share their code with others.
 - Security issues
    - Scribble has no way to interface directly with local files, make unsafe system calls, or anything similar. This means that users can execute other's Scribble files immediately after downloading without fear of accidentally running malware.
- Fun and education
    - Modern day programming education is very focused around using LLMs to write code. In my opinion, this takes the joy out of learning to code, especially for new developers. This language aims to provide a simple syntax that is both fun to use and teaches new developers how to think like a programmer, without having to rely on prompting.
    - The idea isn't to develop the next hackathon-winning app with this language, but instead just focus on making something cool for others to enjoy, while solving problems along the way.

## Progress

- [X] Lexer
    - [X] Unit tests
- [X] Parser
    - [X] Unit tests
- [ ] Interpreter
    - [X] General outline + interpreting expressions
    - [X] Built in function support
    - [X] First "Hello World"
    - [X] Add new AST nodes to debug logger
    - [X] Unit tests
    - [X] Array support
        - [X] Creation of multi-dimensional arrays
        - [X] Len function
        - [X] Unit tests
    - [X] (Basic) Object support
    - [X] Add new error types to err.cpp
    - [ ] File imports
    - [X] Safe global variable access
    - [X] Concurrent methods (async, auto_coroutine)
    - [X] Improve `repeat` loops to have built in counters (better for indexing)
    - [X] Short-circuit boolean expressions
    - [X] Nested error reporting for functions
    - [X] Add rule to interpreter where same name variables in the same scope are not allowed
- [X] Graphics module
- [X] Input module
- [X] Graphics module improvements
    - [X] Collision detection
    - [X] Sprites loaded from files
- [X] Prefabs (aka "classes")

## Language Grammar
```EBNF
program = {import_statement} , {core_function | function_def | variable_def | prefab_def}

import_statement    = 'use' , chained_identifier , 'as' , chained_identifier

core_function       = start_func | update_func
start_func          = ':START:', '{' , body , '}'
update_func         = ':UPDATE:', '{' , body , '}'


# Function declarations:
VALID_FUNCTION_MODIFIER = 'thread' | 'quiet' |  # room to grow with more function modifiers

function_def        = [function_modifier] , 'func' , identifier , '(' , [parameters] , ')' , '{' , body , '}'

function_modifier   = '[' , VALID_FUNCTION_MODIFIER , {',' , VALID_FUNCTION_MODIFIER} , ']'

# function_call
function_call       = normal_fun_call | built_in_fun_call

normal_fun_call     = chained_identifier , '(' , [arguments] , ')'
built_in_fun_call   = ':' , identifier , '(' , [arguments] , ')'

parameters          = VARTYPE , identifier , {',' , VARTYPE , identifier}
arguments           = expression , {',' , expression}

return_statement    = 'return' , [expression]

# Function bodies:
body                = {(variable_def 
                    | variable_assign 
                    | branch 
                    | function_call
                    | loop
                    | return_statement) , [';']}

# variables
variable_def        = VARTYPE , identifier , {',' , identifier} , ['=' , expression]
variable_assign     = variable_reference , ASSIGN_OP , expression

variable_reference  = chained_identifier
                    | built_in_var_ref
                    
built_in_var_ref    = '$' , identifier

arr_index           = '[' , [expression , {',' , expression}] , ']'

ASSIGN_OP           = '='
                    | '+='
                    | '-='
                    | '/='
                    | '*='
INCR_DECR_OP        = '--' | '++'

VARTYPE             = ('num' | 'float' | 'bool' | 'string' | CLASS_NAME) , [arr_index]

# branches
branch              = branch_if ,  {branch_else_if} , [branch_else]

branch_if           = 'if' , expression , '{' , body , '}'
branch_else_if      = 'else if' , expression , '{' , body , '}'
branch_else         = 'else' , '{' , body , '}'

# loops
loop                = while_loop | repeat_loop

while_loop          = 'while' , expression , '{' , body , '}'
repeat_loop         = 'repeat' , expression , ['#' , identifier] , '{' , body , '}'

chained_identifier  = {(function_call | identifier) , [arr_index] , '.'} , (function_call | identifier) , [arr_index]

# prefabs

prefab_def          = 'prefab' , identifier , '{' , { variable_def | function_def } '}'

# mathematical and boolean expressions
expression          = exp_orl
exp_orl             = exp_andl , { '||' , exp_andl }
exp_andl            = exp_or , { '&&' , exp_or }
exp_or              = exp_xor , { '|' , exp_xor }
exp_xor             = exp_and , { '^' , exp_and }
exp_and             = exp_eq , { '&' , exp_eq }
exp_eq              = exp_cmp , { ('==' | '!=') , exp_cmp }
exp_cmp             = exp_shft , { ('<' | '<=' | '>' | '>=') , exp_shft }
exp_shft            = exp_add , { ('<<' , '>>') , exp_add }
exp_add             = exp_mult , { ('+' | '-') , exp_mult }
exp_mult            = exp_pow , { ('*' | '/' | '%') , exp_pow }
exp_pow             = exp_not , [ '**' , exp_pow ]
exp_not             = ['!'] , exp_primary
exp_primary         = variable_reference
                    | literal
                    | '(' , expression , ')'
                    | function_call
```

NB: Grammar assumes whitespace has been stripped from the output of the lexer 

## Precedence Table

Derived from C, but stripped down a lot

| Precedence  | Operator / Constructs                                               | Associativity |
| ----------- | ------------------------------------------------------------------- | ------------- |
| 1 (highest) | Primary: variable_reference, literal, ( expression ), function_call | N/A           |
| 2           | `!`                                                                 | Right-to-left |
| 3           | `**`                                                                | Right-to-left |
| 4           | `*`, `/`, `%`                                                       | Left-to-right |
| 5           | `+`, `-`                                                            | Left-to-right |
| 6           | `<<`, `>>`                                                          | Left-to-right |
| 7           | `>`, `>=`, `<`, `<=`                                                | Left-to-right |
| 8           | `==`, `!=`                                                          | Left-to-right |
| 9           | `&`                                                                 | Left-to-right |
| 10          | `^`                                                                 | Left-to-right |
| 11          | Bitwise OR                                                          | Left-to-right |
| 12          | Logical AND                                                         | Left-to-right |
| 13          | Logical OR                                                          | Left-to-right |

## Example

<!--> Using Rust as the language type because it has the closest syntax highlighting <-->
```rust
use my_library as lib
use folder.fancy_graphics as graph

num count = 0;
num lives = 5           // optional semicolons
GameObject[5, 4] grid;  // arrays are fixed-size C# style dynamically allocated arrays

// :START: runs before anything else, even coroutines
:START: {
    lives += 1
}

:UPDATE: {
    if count > 4 {
        count = 0; lives--
    }
}

// routine that starts automatically and runs parallel to the main program
[coroutine]
func counterCoroutine() {
    while (true) {
        count++
        :wait(0.1) // built in function for waiting (0.1 seconds)
    }
}
```