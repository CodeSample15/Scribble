#pragma once

#include <string>
#include <vector>
#include <SFML/Graphics.hpp>

#include "interpreter.hpp"

#define OBJECT_DEFAULT_WIDTH 50
#define OBJECT_DEFAULT_HEIGHT 50

namespace TemplateObjects {
    /*
        Base class to allow the creation of objects that have properties.

        For example:
            x.something
            y.doSomething()
        
        Thanks to the `CHAIN` AST node, these can be chained together:
            x.returnSomething().doSomething().getValue().value

        This class represents just one step in this chain, what it returns is up to how `CallFunction` and `GetValue`
        is defined for the child classes.
    */
    class VariableWithProperties {
    public:
        virtual ~VariableWithProperties() = 0;
        virtual Interpreter::AnyValue CallFunction(Interpreter::Executor &e, std::string name, std::vector<Interpreter::AnyValue> args) = 0;
        virtual Interpreter::AnyValue GetValue(Interpreter::Executor &e, std::string name) = 0;
    };

    /* 
        Language level datatype, represents physical items on the screen
    */
    class GameObject : public VariableWithProperties {
    public:
        GameObject();
        GameObject(GameObject* other); // for copies

        Interpreter::AnyValue CallFunction(Interpreter::Executor &e, std::string name, std::vector<Interpreter::AnyValue> args);
        Interpreter::AnyValue GetValue(Interpreter::Executor &e, std::string name);

        void updateIcon(); // push color + size + location changes from object variables to SFML object
        void setColor(int r, int g, int b, int a=255);

        std::shared_ptr<sf::Drawable> icon;
        std::shared_ptr<std::mutex> fieldMutex; // used to lock all object fields
    private:
        template<typename T>
        size_t newVariable(std::string name, Interpreter::EVAL_RES_TYPE type, T value) {
            variables.push_back({name, Interpreter::AnyValue{
                {1},
                std::make_shared<T>(value),
                std::make_shared<std::mutex>(), // all gameobject variables are treated as global. Shouldn't affect performance too much and avoids a bit of headache for me
                type
            }});
            return variables.size()-1;
        }

        /*
            GameObjects can be created in the global variable space, in which case they will be constructed with mutexes to protect their variables
            To ensure thread safety, all internal functions of GameObjects should respect these protections before 
        */
        template<typename T>
        T getVarLocked(size_t varIndex) {
            variables[varIndex].second.mu->lock();
            T tmp = *(T*)variables[varIndex].second.value.get();
            variables[varIndex].second.mu->unlock();
            return tmp;
        }

        template<typename T>
        void setVarLocked(size_t varIndex, T value) {
            variables[varIndex].second.mu->lock();
            *(T*)variables[varIndex].second.value.get() = value;
            variables[varIndex].second.mu->unlock();
        }

        SymbolTableValues variables;

        bool isShape; // whether this is an image or a shape (determines how icon should be casted when editing the icon's properties)
        sf::Texture loadedTexture;

        // to make accessing certain variables quicker (O(1) instead of O(n) algorithm to find index of variable)
        size_t  X_VAR_INDEX, Y_VAR_INDEX, WIDTH_VAR_INDEX, HEIGHT_VAR_INDEX, ROTATION_VAR_INDEX, VISIBLE_VAR_INDEX,
                COLORR_VAR_INDEX, COLORG_VAR_INDEX, COLORB_VAR_INDEX, COLORA_VAR_INDEX;
    };

    // User defined object (similar to "class" in C++)
    class Prefab : VariableWithProperties {
    public:
        Prefab(std::string objName);
        Prefab(Prefab* other);

        Interpreter::AnyValue CallFunction(Interpreter::Executor &e, std::string name, std::vector<Interpreter::AnyValue> args);
        Interpreter::AnyValue GetValue(Interpreter::Executor &e, std::string name);

        static void registerNewPrefab(Interpreter::Executor &e, std::string name, SymbolTableValues variables, UserDefinedFuncMap functions);
    private:
        static std::unordered_map<std::string, std::pair<SymbolTableValues, UserDefinedFuncMap>> definedPrefabs;

        std::shared_ptr<std::mutex> fieldMutex;
        std::string type;
        SymbolTableValues variables;
        UserDefinedFuncMap functions;
    };

    class FileImport : VariableWithProperties {
    public:
        FileImport(Interpreter::Executor* parentModule, std::string srcFilePath, std::string moduleName, std::vector<std::string> &importedFiles);

        Interpreter::AnyValue CallFunction(Interpreter::Executor &e, std::string name, std::vector<Interpreter::AnyValue> args);
        Interpreter::AnyValue GetValue(Interpreter::Executor &e, std::string name);

        static std::unordered_map<std::string, Interpreter::AnyValue> importedModules;
    private:
        Interpreter::Executor executor;
    };
}