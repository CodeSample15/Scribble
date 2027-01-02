#pragma once

#include <vector>
#include <memory>
#include <thread>

#include "interpreter.hpp"

namespace Concurrent {
    struct queue_node {
        Interpreter::Executor* executor;
        std::shared_ptr<AST_Node> rootNode;
        std::shared_ptr<Interpreter::SymbolTable> memTable;

        std::shared_ptr<queue_node> next;
    };

    class ThreadManager {
    public:
        ThreadManager();
        ~ThreadManager();

        void start();
        void stop();
        void QueueThread(Interpreter::Executor* executor, std::shared_ptr<AST_Node> node, std::shared_ptr<Interpreter::SymbolTable> memTable);
    private:
        std::shared_ptr<queue_node> threadQueue; // queue of root nodes ready to be started as threads 

        std::vector<std::shared_ptr<bool>> doneFlags;
        std::vector<std::thread> threads;

        bool managerThreadRunning;
        void managerThreadFunc();

        std::thread managerThread;
    };
}