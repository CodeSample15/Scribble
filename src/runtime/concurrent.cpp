#include "runtime/concurrent.hpp"

using namespace std;

ThreadManager::ThreadManager() : 
    managerThreadRunning(false), 
    threadQueueHead(nullptr), 
    threadQueueTail(nullptr) {}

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
    next->next = nullptr;
    
    // while(!threadQueueTail.load) {}
}

void ThreadManager::managerThreadFunc() {
    while(Interpreter::ThreadStopFlag != nullptr && *Interpreter::ThreadStopFlag) {
        // if(threadQueue.load() != nullptr) {
            
        // }

        // check for finished threads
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