#pragma once

#include <vector>
#include <memory>
#include <thread>
#include "interpreter.hpp"

class ThreadManager {
public:
    ThreadManager();
    ~ThreadManager();

    void start();
    void QueueThread(std::shared_ptr<AST_Node> node, std::vector<Interpreter::AnyValue> &args);
private:
    struct queue_node {
        std::shared_ptr<AST_Node> rootNode;
        std::vector<Interpreter::AnyValue> args;
        std::atomic<std::shared_ptr<queue_node>> next;
    };

    std::shared_ptr<queue_node> threadQueueHead; // queue of root nodes ready to be started as threads 
    std::shared_ptr<queue_node> threadQueueTail;

    std::vector<bool> doneFlags;
    std::vector<std::thread> threads;

    bool managerThreadRunning;
    void managerThreadFunc();

    std::thread managerThread;
};