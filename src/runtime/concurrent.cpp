#include "runtime/concurrent.hpp"
#include "utils/helpers.hpp"
#include "debug.hpp"

using namespace std;

ThreadManager::ThreadManager() : 
    managerThreadRunning(false), 
    threadQueue(nullptr) {}

ThreadManager::~ThreadManager() {
    if(managerThreadRunning)
        managerThread.join();
}

void ThreadManager::start() {
    managerThread = thread(managerThreadFunc);
    managerThreadRunning = true;
}

void ThreadManager::QueueThread(shared_ptr<AST_Node> node, vector<Interpreter::AnyValue> &args) {
    std::shared_ptr<queue_node> next = make_shared<queue_node>();
    next->rootNode = node;
    next->args = args;

    do {
        next->next = threadQueue;
    } while(!threadQueue.compare_exchange_weak(next->next, next));
}

void ThreadManager::managerThreadFunc() {
    while(Interpreter::ThreadStopFlag != nullptr && *Interpreter::ThreadStopFlag) {
        // pop ALL queued jobs from the stack to avoid skipping jobs
        while(threadQueue.load() != nullptr) {
            // atomic pop from queue (lock free)
            shared_ptr<queue_node> next;
            do {
                next = threadQueue.load();
            } while(!threadQueue.compare_exchange_weak(next, next->next));

            // extract information from popped item
            auto root = next->rootNode;
            auto args = next->args;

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