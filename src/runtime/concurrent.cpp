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
        managerThread.join();
        for(auto &t : threads)
            t.join();
        managerThreadRunning = false;
    }
}

void Concurrent::ThreadManager::QueueThread(shared_ptr<AST_Node> node, vector<Interpreter::AnyValue> &args) {
    std::shared_ptr<queue_node> next = make_shared<queue_node>();
    next->rootNode = node;
    next->args = make_shared<vector<Interpreter::AnyValue>>(args);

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
            } while(!atomic_compare_exchange_weak(&threadQueue, &next, next->next));

            // extract information from popped item
            auto root = next->rootNode;
            auto args = *next->args;

            // prepare data to be used in the new thread
            size_t id = threads.size();
            string funcName = root->children[0]->tok->lexeme;
            auto params = Utils::getFuncParamsFromNode(root);
            auto funcStack = Utils::createMemTableFromArgs(nullptr, params, args);

            // create the thread and the finish flag
            doneFlags.push_back(false);
            threads.push_back(thread([this, id, root, funcStack, funcName] {
                try {
                    auto returnCtx = make_shared<Interpreter::AnyValue>();
                    Interpreter::eval(root->children[root->children.size()-1], returnCtx, nullptr, funcStack);
                } catch(ScribbleErr &e) {
                    logErr("Parallel function call '" + funcName + "' failed at [line, col] = (" + to_string(e.line) + ", " + to_string(e.col) + ")\nReason: " + e.msg);
                }

                doneFlags[id] = true;
            }));
        }

        // check for finished threads and clean up after them
        for(size_t i=0; i<doneFlags.size(); i++) {
            if(doneFlags[i]) {
                threads[i].join();

                doneFlags.erase(doneFlags.begin()+i);
                threads.erase(threads.begin()+i);
                i--;
            }
        }
    }
}