#pragma once

#include <string>
#include <vector>
#include <SFML/Graphics.hpp>

#include "interpreter.hpp"

#define OBJECT_DEFAULT_WIDTH 50
#define OBJECT_DEFAULT_HEIGHT 50

namespace TemplateObjects {
    class VariableWithProperties {
    public:
        virtual ~VariableWithProperties() = 0;
        virtual Interpreter::AnyValue CallFunction(std::string name, std::vector<Interpreter::AnyValue> args) = 0;
        virtual Interpreter::AnyValue GetValue(std::string name) = 0;
    };

    // Language level datatype, represents physical items on the screen
    class GameObject : public VariableWithProperties {
    public:
        GameObject();
        GameObject(GameObject* other); // for copies

        Interpreter::AnyValue CallFunction(std::string name, std::vector<Interpreter::AnyValue> args);
        Interpreter::AnyValue GetValue(std::string name);

        void updateIcon(); // push color + size + location changes from object variables to SFML object
        void setColor(int r, int g, int b, int a=255);

        std::shared_ptr<sf::Drawable> icon;
    private:
        template<typename T>
        size_t newVariable(std::string name, Interpreter::EVAL_RES_TYPE type, T value) {
            variables.push_back({name, Interpreter::AnyValue{
                {1},
                std::make_shared<T>(value),
                nullptr,
                type
            }});
            return variables.size()-1;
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

        Interpreter::AnyValue CallFunction(std::string name, std::vector<Interpreter::AnyValue> args);
        Interpreter::AnyValue GetValue(std::string name);

        static void registerNewPrefab(std::string name, SymbolTableValues variables, UserDefinedFuncMap functions);
    private:
        static std::unordered_map<std::string, std::pair<SymbolTableValues, UserDefinedFuncMap>> definedPrefabs;

        std::string type;
        SymbolTableValues variables;
        UserDefinedFuncMap functions;
    };
}