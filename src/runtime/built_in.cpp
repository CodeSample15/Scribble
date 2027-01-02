#include <thread>
#include <memory>
#include <chrono>
#include <random>

#include "runtime/built_in.hpp"
#include "runtime/graphics.hpp"
#include "utils/helpers.hpp"
#include "err.hpp"
#include "debug.hpp"

#define PI 3.141592
#define NOVALUE AnyValue{{}, nullptr, nullptr, EVAL_RES_TYPE::None}

using namespace std;
using namespace Interpreter;

shared_mutex BuiltIn::BuiltInVarMut;

// built in functions prototypes
AnyValue BI_fun_print(vector<AnyValue>);
AnyValue BI_fun_shape(vector<AnyValue>);
AnyValue BI_fun_len(vector<AnyValue>);
AnyValue BI_fun_wait(vector<AnyValue>);
AnyValue BI_fun_async(vector<AnyValue>);

AnyValue BI_fun_sqrt(vector<AnyValue>);
AnyValue BI_fun_ceil(vector<AnyValue>);
AnyValue BI_fun_floor(vector<AnyValue>);
AnyValue BI_fun_round(vector<AnyValue>);
AnyValue BI_fun_cos(vector<AnyValue>);
AnyValue BI_fun_sin(vector<AnyValue>);
AnyValue BI_fun_tan(vector<AnyValue>);
AnyValue BI_fun_abs(vector<AnyValue>);

AnyValue BI_fun_rand(vector<AnyValue>);
AnyValue BI_fun_rand_range(vector<AnyValue>);

AnyValue BI_fun_drawLine(vector<AnyValue>);

static chrono::steady_clock::time_point LastFrameTime;
static bool RanFirstFrame = false;

static Concurrent::ThreadManager* ThreadManagerPtr = nullptr;

// helper prototypes
void assert_arg_types(string funName, vector<EVAL_RES_TYPE> types, vector<AnyValue> &args);

void BuiltIn::init(SymbolTableValues &memory, PreMadeFunctions &funcs) {
    memory.clear();
    memory.emplace_back("JOY_X", AnyValue{{1}, make_shared<SCRIBBLE_FLOAT_REP>(0), nullptr, EVAL_RES_TYPE::Float});
    memory.emplace_back("JOY_Y", AnyValue{{1}, make_shared<SCRIBBLE_FLOAT_REP>(0), nullptr, EVAL_RES_TYPE::Float});

    memory.emplace_back("BTN_A", AnyValue{{1}, make_shared<bool>(false), nullptr, EVAL_RES_TYPE::Bool});
    memory.emplace_back("BTN_B", AnyValue{{1}, make_shared<bool>(false), nullptr, EVAL_RES_TYPE::Bool});
    memory.emplace_back("BTN_C", AnyValue{{1}, make_shared<bool>(false), nullptr, EVAL_RES_TYPE::Bool});
    memory.emplace_back("BTN_ESC", AnyValue{{1}, make_shared<bool>(false), nullptr, EVAL_RES_TYPE::Bool});

    memory.emplace_back("MOUSE_X", AnyValue{{1}, make_shared<SCRIBBLE_FLOAT_REP>(0), nullptr, EVAL_RES_TYPE::Float});
    memory.emplace_back("MOUSE_Y", AnyValue{{1}, make_shared<SCRIBBLE_FLOAT_REP>(0), nullptr, EVAL_RES_TYPE::Float});

    memory.emplace_back("SCREEN_WIDTH", AnyValue{{1}, make_shared<SCRIBBLE_NUM_REP>(0), nullptr, EVAL_RES_TYPE::Num});
    memory.emplace_back("SCREEN_HEIGHT", AnyValue{{1}, make_shared<SCRIBBLE_NUM_REP>(0), nullptr, EVAL_RES_TYPE::Num});
    memory.emplace_back("DTIME", AnyValue{{1}, make_shared<SCRIBBLE_FLOAT_REP>(0), nullptr, EVAL_RES_TYPE::Float});

    funcs.clear();
    funcs.insert({PRINT_FUNC_NAME, BI_fun_print});
    funcs.insert({SHAPE_FUNC_NAME, BI_fun_shape});
    funcs.insert({LEN_FUNC_NAME, BI_fun_len});
    funcs.insert({WAIT_FUNC_NAME, BI_fun_wait});
    funcs.insert({ASYNC_FUNC_NAME, BI_fun_async});

    funcs.insert({SQRT_FUNC_NAME, BI_fun_sqrt});
    funcs.insert({CEIL_FUNC_NAME, BI_fun_ceil});
    funcs.insert({FLOOR_FUNC_NAME, BI_fun_floor});
    funcs.insert({ROUND_FUNC_NAME, BI_fun_round});
    funcs.insert({COS_FUNC_NAME, BI_fun_cos});
    funcs.insert({SIN_FUNC_NAME, BI_fun_sin});
    funcs.insert({TAN_FUNC_NAME, BI_fun_tan});
    funcs.insert({ABS_FUNC_NAME, BI_fun_abs});

    funcs.insert({RAND_FUNC_NAME, BI_fun_rand});
    funcs.insert({RAND_RANGE_FUNC_NAME, BI_fun_rand_range});

    funcs.insert({LINE_FUNC_NAME, BI_fun_drawLine});
}

void BuiltIn::assignThreadManager(Concurrent::ThreadManager* tmanager) {
    ThreadManagerPtr = tmanager;
}

void BuiltIn::update(SymbolTableValues &memory) {
    sf::Vector2i mouseLocalPosition = Graphics::getMouseWindowLoc();

    // acquire coarse grained unique lock on all of the built in variables for thread safety (updates happen atomically)
    unique_lock lk(BuiltIn::BuiltInVarMut);

    for(auto &p : memory) {
        if (p.first == "JOY_X") {
            // TODO: use SFML Joystick to make Scribble work with joysticks
            *(SCRIBBLE_FLOAT_REP*)p.second.value.get() = (sf::Keyboard::isKeyPressed(sf::Keyboard::Scan::Right) ? 1 : 0) + (sf::Keyboard::isKeyPressed(sf::Keyboard::Scan::Left) ? -1 : 0);
        } 
        else if (p.first == "JOY_Y") {
            *(SCRIBBLE_FLOAT_REP*)p.second.value.get() = (sf::Keyboard::isKeyPressed(sf::Keyboard::Scan::Up) ? 1 : 0) + (sf::Keyboard::isKeyPressed(sf::Keyboard::Scan::Down) ? -1 : 0);
        } 
        else if (p.first == "BTN_A") {
            *(bool*)p.second.value.get() = sf::Keyboard::isKeyPressed(sf::Keyboard::Scan::Z);
        } 
        else if (p.first == "BTN_B") {
            *(bool*)p.second.value.get() = sf::Keyboard::isKeyPressed(sf::Keyboard::Scan::X);
        } 
        else if (p.first == "BTN_C") {
            *(bool*)p.second.value.get() = sf::Keyboard::isKeyPressed(sf::Keyboard::Scan::C);
        } 
        else if (p.first == "BTN_ESC") {
            *(bool*)p.second.value.get() = sf::Keyboard::isKeyPressed(sf::Keyboard::Scan::Escape);
        } 
        else if (p.first == "MOUSE_X") {
            *(SCRIBBLE_FLOAT_REP*)p.second.value.get() = mouseLocalPosition.x;
        } 
        else if (p.first == "MOUSE_Y") {
            *(SCRIBBLE_FLOAT_REP*)p.second.value.get() = mouseLocalPosition.y;
        } 
        else if (p.first == "SCREEN_WIDTH") {
            *(SCRIBBLE_NUM_REP*)p.second.value.get() = Graphics::ScreenWidth;
        } 
        else if (p.first == "SCREEN_HEIGHT") {
            *(SCRIBBLE_NUM_REP*)p.second.value.get() = Graphics::ScreenHeight;
        } 
        else if (p.first == "DTIME") {
            auto now = chrono::steady_clock::now();
            *(SCRIBBLE_FLOAT_REP*)p.second.value.get() = RanFirstFrame ? 
                                                        (float)chrono::duration_cast<chrono::nanoseconds>(now - LastFrameTime).count() / 10000000
                                                        : 0;
            LastFrameTime = now;
            RanFirstFrame = true;
        }
    }
}

// define built in functions
AnyValue BI_fun_print(vector<AnyValue> args) {
    assert_arg_types(PRINT_FUNC_NAME, {EVAL_RES_TYPE::String}, args);
    if(args[0].dimension.size() == 0 || args[0].dimension.size() > 1 || args[0].dimension[0] != 1)
        throw ScribbleErr{0,0, "Function got argument with dimension != {1}", ERR_TYPE::INVALID_FUN_CALL};
    log(*(string*)args[0].value.get());
    return NOVALUE;
}

AnyValue BI_fun_shape(vector<AnyValue> args) {
    assert_arg_types(LEN_FUNC_NAME, {EVAL_RES_TYPE::None}, args); // None type expected because arg can be of any type
    if(args[0].dimension.size() == 0)
        throw ScribbleErr{0,0, "Function got invalid argument", ERR_TYPE::INVALID_FUN_CALL};

    shared_ptr<vector<AnyValue>> res = make_shared<vector<AnyValue>>();
    for(int i : args[0].dimension) {
        res->push_back(AnyValue{
            {1},
            make_shared<SCRIBBLE_NUM_REP>(i),
            nullptr,
            EVAL_RES_TYPE::Num
        });
    }

    return AnyValue {
        {(int)res->size()},
        res,
        nullptr,
        EVAL_RES_TYPE::Num
    };
}

AnyValue BI_fun_len(vector<AnyValue> args) {
    assert_arg_types(LEN_FUNC_NAME, {EVAL_RES_TYPE::None}, args); // None type expected because arg can be of any type
    if(args[0].dimension.size() == 0)
        throw ScribbleErr{0,0, "Function got invalid argument", ERR_TYPE::INVALID_FUN_CALL};

    SCRIBBLE_NUM_REP res = args[0].dimension[0];

    return AnyValue {
        {1},
        make_shared<SCRIBBLE_NUM_REP>(res),
        nullptr,
        EVAL_RES_TYPE::Num
    };
}

AnyValue BI_fun_wait(vector<AnyValue> args) {
    if(args.size()!=1)
        throw ScribbleErr{0,0, "Function got " + to_string(args.size()) + " arguments, expected 1", ERR_TYPE::INVALID_FUN_CALL};
    if(args[0].dimension.size() == 0 || args[0].dimension.size() > 1 || args[0].dimension[0] != 1)
        throw ScribbleErr{0,0, "Function got argument with dimension != {1}", ERR_TYPE::INVALID_FUN_CALL};

    SCRIBBLE_FLOAT_REP sleepTime = 0;
    if(args[0].type == EVAL_RES_TYPE::Num)
        sleepTime = *(SCRIBBLE_NUM_REP*)args[0].value.get();
    else if(args[0].type == EVAL_RES_TYPE::Float)
        sleepTime = *(SCRIBBLE_FLOAT_REP*)args[0].value.get();
    else
        throw ScribbleErr{0,0, "Function expected argument type <Num> or <Float>", ERR_TYPE::INVALID_FUN_CALL};
    
    this_thread::sleep_for(chrono::milliseconds(size_t(1000*sleepTime)));

    return NOVALUE;
}

// IMPORTANT: This built in function can only be called from the main module. The Interpreter should handle detecting this
AnyValue BI_fun_async(vector<AnyValue> args) {
    if(Executor::mainModulePtr == nullptr)
        throw ScribbleErr{0,0, "Unable to run async function! No main module declared", ERR_TYPE::INVALID_FUN_CALL};
    if(args.size()<1)
        throw ScribbleErr{0,0, "Function got " + to_string(args.size()) + " arguments, expected at least 1", ERR_TYPE::INVALID_FUN_CALL};

    string funcName;
    shared_ptr<AST_Node> funcRoot = nullptr;
    auto executor = Interpreter::Executor::mainModulePtr;

    bool moduleProvided = false;

    // extract the name of the function to run asynchronously
    if(args[0].type == EVAL_RES_TYPE::String) {
        funcName = *(string*)args[0].value.get();

        // search for the function in the current execution environment
        auto funcRootSearch = Executor::mainModulePtr->Functions.find(funcName);
        if(funcRootSearch == Executor::mainModulePtr->Functions.end())
            throw ScribbleErr{0,0, "Function '" + funcName + "' does not exist", ERR_TYPE::INVALID_SYMBOL};
        
        funcRoot = funcRootSearch->second;
    } 
    else if(args[0].type == EVAL_RES_TYPE::Imported && args.size() > 1 && args[1].type == EVAL_RES_TYPE::String) {
        // user passed a parent module to run the function from
        auto castedImport = (TemplateObjects::FileImport*)args[0].value.get();

        funcName = *(string*)args[1].value.get();
        funcRoot = castedImport->getFunction(funcName);
        executor = castedImport->getExecutor();

        moduleProvided = true;
    } 
    else {
        throw ScribbleErr{0,0, "Function expected arguments types [<Module>], <String>, <Any>, ...", ERR_TYPE::INVALID_FUN_CALL};
    }

    auto funcArgs = vector<AnyValue>(args.begin()+(moduleProvided ? 2 : 1), args.end());
    auto params = Utils::getFuncParamsFromNode(*Interpreter::Executor::mainModulePtr, funcRoot);

    // create the mem table now so that values are pass by value immediately instead of when they're queued (avoids race conditions when values leave scope)
    // this allows the function to get queued with all the values it needs instead of it fetching them once the thread gets started.
    // Create the mem table using forcePassByValue=true to avoid race conditions with unprotected shared memory
    auto memTable = Utils::createMemTableFromArgs(funcRoot, params, funcArgs, true);

    // queue function to be ran on a separate thread
    if(ThreadManagerPtr != nullptr)
        ThreadManagerPtr->QueueThread(executor, funcRoot, memTable);

    return NOVALUE;
}

AnyValue BI_fun_sqrt(vector<AnyValue> args) {
    if(args.size()!=1)
        throw ScribbleErr{0,0, "Function got " + to_string(args.size()) + " arguments, expected 1", ERR_TYPE::INVALID_FUN_CALL};

    try {
        double val = Utils::extractNumValue(args[0], nullptr);
        return AnyValue{{1}, make_shared<SCRIBBLE_FLOAT_REP>(sqrt(val)), nullptr, EVAL_RES_TYPE::Float};
    } catch(ScribbleErr &err) {
        throw ScribbleErr{0, 0, err.msg, ERR_TYPE::INVALID_FUN_CALL};
    }
    return NOVALUE;
}

AnyValue BI_fun_ceil(vector<AnyValue> args) {
    if(args.size()!=1)
        throw ScribbleErr{0,0, "Function got " + to_string(args.size()) + " arguments, expected 1", ERR_TYPE::INVALID_FUN_CALL};

    try {
        double val = Utils::extractNumValue(args[0], nullptr);
        return AnyValue{{1}, make_shared<SCRIBBLE_FLOAT_REP>(ceil(val)), nullptr, EVAL_RES_TYPE::Float};
    } catch(ScribbleErr &err) {
        throw ScribbleErr{0, 0, err.msg, ERR_TYPE::INVALID_FUN_CALL};
    }
    return NOVALUE;
}

AnyValue BI_fun_floor(vector<AnyValue> args) {
    if(args.size()!=1)
        throw ScribbleErr{0,0, "Function got " + to_string(args.size()) + " arguments, expected 1", ERR_TYPE::INVALID_FUN_CALL};

    try {
        double val = Utils::extractNumValue(args[0], nullptr);
        return AnyValue{{1}, make_shared<SCRIBBLE_FLOAT_REP>(floor(val)), nullptr, EVAL_RES_TYPE::Float};
    } catch(ScribbleErr &err) {
        throw ScribbleErr{0, 0, err.msg, ERR_TYPE::INVALID_FUN_CALL};
    }
    return NOVALUE;
}

AnyValue BI_fun_round(vector<AnyValue> args) {
    if(args.size()!=1)
        throw ScribbleErr{0,0, "Function got " + to_string(args.size()) + " arguments, expected 1", ERR_TYPE::INVALID_FUN_CALL};

    try {
        double val = Utils::extractNumValue(args[0], nullptr);
        return AnyValue{{1}, make_shared<SCRIBBLE_FLOAT_REP>(round(val)), nullptr, EVAL_RES_TYPE::Float};
    } catch(ScribbleErr &err) {
        throw ScribbleErr{0, 0, err.msg, ERR_TYPE::INVALID_FUN_CALL};
    }
    return NOVALUE;
}

AnyValue BI_fun_cos(vector<AnyValue> args) {
    if(args.size()!=1)
        throw ScribbleErr{0,0, "Function got " + to_string(args.size()) + " arguments, expected 1", ERR_TYPE::INVALID_FUN_CALL};

    try {
        double val = Utils::extractNumValue(args[0], nullptr);
        return AnyValue{{1}, make_shared<SCRIBBLE_FLOAT_REP>(cos(val * PI / 180)), nullptr, EVAL_RES_TYPE::Float};
    } catch(ScribbleErr &err) {
        throw ScribbleErr{0, 0, err.msg, ERR_TYPE::INVALID_FUN_CALL};
    }
    return NOVALUE;
}

AnyValue BI_fun_sin(vector<AnyValue> args) {
    if(args.size()!=1)
        throw ScribbleErr{0,0, "Function got " + to_string(args.size()) + " arguments, expected 1", ERR_TYPE::INVALID_FUN_CALL};

    try {
        double val = Utils::extractNumValue(args[0], nullptr);
        return AnyValue{{1}, make_shared<SCRIBBLE_FLOAT_REP>(sin(val * PI / 180)), nullptr, EVAL_RES_TYPE::Float};
    } catch(ScribbleErr &err) {
        throw ScribbleErr{0, 0, err.msg, ERR_TYPE::INVALID_FUN_CALL};
    }
    return NOVALUE;
}

AnyValue BI_fun_tan(vector<AnyValue> args) {
    if(args.size()!=1)
        throw ScribbleErr{0,0, "Function got " + to_string(args.size()) + " arguments, expected 1", ERR_TYPE::INVALID_FUN_CALL};

    try {
        double val = Utils::extractNumValue(args[0], nullptr);
        return AnyValue{{1}, make_shared<SCRIBBLE_FLOAT_REP>(tan(val * PI / 180)), nullptr, EVAL_RES_TYPE::Float};
    } catch(ScribbleErr &err) {
        throw ScribbleErr{0, 0, err.msg, ERR_TYPE::INVALID_FUN_CALL};
    }
    return NOVALUE;
}

AnyValue BI_fun_abs(vector<AnyValue> args) {
    if(args.size()!=1)
        throw ScribbleErr{0,0, "Function got " + to_string(args.size()) + " arguments, expected 1", ERR_TYPE::INVALID_FUN_CALL};

    try {
        double val = Utils::extractNumValue(args[0], nullptr);
        return AnyValue{{1}, make_shared<SCRIBBLE_FLOAT_REP>(abs(val)), nullptr, EVAL_RES_TYPE::Float};
    } catch(ScribbleErr &err) {
        throw ScribbleErr{0, 0, err.msg, ERR_TYPE::INVALID_FUN_CALL};
    }
    return NOVALUE;
}

AnyValue BI_fun_rand(vector<AnyValue> args) {
    if(args.size()!=0)
        throw ScribbleErr{0,0, "Function got " + to_string(args.size()) + " arguments, expected 0", ERR_TYPE::INVALID_FUN_CALL};

    static thread_local std::mt19937 generator;
    std::uniform_real_distribution<SCRIBBLE_FLOAT_REP> distribution(0,1);

    return AnyValue{{1}, make_shared<SCRIBBLE_FLOAT_REP>(distribution(generator)), nullptr, EVAL_RES_TYPE::Float};
}

AnyValue BI_fun_rand_range(vector<AnyValue> args) {
    assert_arg_types(RAND_RANGE_FUNC_NAME, {EVAL_RES_TYPE::Num, EVAL_RES_TYPE::Num}, args);

    try {
        SCRIBBLE_NUM_REP min = Utils::extractNumValue(args[0], nullptr);
        SCRIBBLE_NUM_REP max = Utils::extractNumValue(args[1], nullptr);

        static thread_local std::mt19937 generator;
        std::uniform_int_distribution<SCRIBBLE_NUM_REP> distribution(min,max);

        return AnyValue{{1}, make_shared<SCRIBBLE_NUM_REP>(distribution(generator)), nullptr, EVAL_RES_TYPE::Num};
    } catch(ScribbleErr &err) {
        throw ScribbleErr{0, 0, err.msg, ERR_TYPE::INVALID_FUN_CALL};
    }
    return NOVALUE;
}

AnyValue BI_fun_drawLine(vector<AnyValue> args) {
    Utils::ASSERT_MAIN_THREAD("drawLine");

    if(args.size() != 4)
        throw ScribbleErr{0,0, "Function got " + to_string(args.size()) + " arguments, expected 4", ERR_TYPE::INVALID_FUN_CALL};

    try {
        double x1 = Utils::extractNumValue(args[0], nullptr);
        double y1 = Utils::extractNumValue(args[1], nullptr);
        double x2 = Utils::extractNumValue(args[2], nullptr);
        double y2 = Utils::extractNumValue(args[3], nullptr);
    
        Graphics::drawLine(x1, y1, x2, y2);
    } catch(ScribbleErr &err) {
        throw ScribbleErr{0, 0, err.msg, ERR_TYPE::INVALID_FUN_CALL};
    }
    return NOVALUE;
}

// define helper functions
void assert_arg_types(string funName, vector<EVAL_RES_TYPE> types, vector<AnyValue> &args) {
    if(types.size() != args.size())
        // position of where error occurred is appended by calling function in interpreter, for now line and column is just zero
        throw ScribbleErr{0,0, "Built in function '" + funName + "' expected " + to_string(types.size()) + " arguments, got " + to_string(args.size()), ERR_TYPE::INVALID_FUN_CALL};

    for(size_t i=0; i<types.size(); i++) {
        if(types[i] == EVAL_RES_TYPE::None) continue;

        if(args[i].type != types[i]) {
            // construct a list of what args were actually expected
            string expectedTypes = "";
            for(size_t j=0; j<types.size(); j++) {
                expectedTypes += data_type_to_string(types[j]);
                if(j+1 < types.size())
                    expectedTypes += ", ";
            }

            // position of where error occurred is appended by calling function in interpreter, for now line and column is just zero
            throw ScribbleErr{0,0, "Invalid call to '" + funName + "': Expected arguments of types <" + expectedTypes + ">", ERR_TYPE::INVALID_FUN_CALL};
        }
    }
}