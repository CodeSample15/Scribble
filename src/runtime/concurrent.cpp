#include <atomic>

#include "runtime/concurrent.hpp"
#include "utils/helpers.hpp"
#include "debug.hpp"

using namespace std;

Concurrent::ThreadManager::ThreadManager() {
    threadQueue = nullptr;
    managerThreadRunning = false;
}

Concurrent::ThreadManager::~ThreadManager() {
    stop();
}

void Concurrent::ThreadManager::start() {
    managerThread = thread([this]{ managerThreadFunc(); });
    managerThreadRunning = true;
}

void Concurrent::ThreadManager::stop() {
    if(managerThreadRunning) {
        if(threads.size() > 0) log("[ThreadManager] Stopping threads...");

        managerThread.join();
        managerThreadRunning = false;
    }
}

void Concurrent::ThreadManager::QueueThread(Interpreter::Executor* executor, shared_ptr<AST_Node> node, shared_ptr<Interpreter::SymbolTable> memTable) {
    std::shared_ptr<queue_node> next = make_shared<queue_node>();
    next->executor = executor;
    next->rootNode = node;
    next->memTable = memTable;

    do {
        next->next = threadQueue;
    } while(!atomic_compare_exchange_weak(&threadQueue, &next->next, next));
}

void Concurrent::ThreadManager::managerThreadFunc() {
    while(Interpreter::ThreadStopFlag != nullptr && !*Interpreter::ThreadStopFlag) {
        // pop ALL queued jobs from the stack to avoid skipping jobs
        while(atomic_load(&threadQueue) != nullptr) {
            // atomic pop from queue (lock free)
            shared_ptr<queue_node> next;
            do {
                next = atomic_load(&threadQueue);
            } while(next!=nullptr && !atomic_compare_exchange_weak(&threadQueue, &next, next->next));

            // extract information from popped item
            auto executor = next->executor;
            auto root = next->rootNode;
            auto funcStack = next->memTable;

            // prepare data to be used in the new thread
            string funcName = root->children[0]->tok->lexeme;
            auto donePtr = make_shared<bool>(false);
            
            // keep track of the function's done flag so we can join the thread when it's done running
            doneFlags.push_back(donePtr);

            threads.push_back(thread([donePtr, executor, root, funcStack, funcName] {
                try {
                    auto returnCtx = make_shared<Interpreter::AnyValue>();
                    returnCtx->type = Interpreter::EVAL_RES_TYPE::EMPTY;
                    MutexPtrVec ownedLocksTmp;
                    executor->eval(root->children[root->children.size()-1], returnCtx, ownedLocksTmp, funcStack);
                } catch(ScribbleErr &e) {
                    if(Interpreter::ThreadStopFlag == nullptr || !*Interpreter::ThreadStopFlag) {
                        logErr("Parallel function call '" + funcName + "' failed at [line, col] = (" + to_string(e.line+1) + ", " + to_string(e.col+1) + ")\nReason: ");
                        string srcCode = executor->moduleSrcCode!=nullptr ? *executor->moduleSrcCode : "";
                        PrintSErrMessage(e, srcCode);
                    }
                }

                *donePtr = true;
            }));
        }

        // check for finished threads and clean up after them
        for(size_t i=0; i<doneFlags.size(); i++) {
            if(*doneFlags[i].get()) {
                threads[i].join();

                doneFlags.erase(doneFlags.begin()+i);
                threads.erase(threads.begin()+i);
                i--;
            }
        }
    }

    // join all hanging threads
    for(auto &t : threads)
        t.join();
}