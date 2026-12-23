#include <algorithm>

#include "runtime/templates.hpp"
#include "runtime/graphics.hpp"
#include "utils/helpers.hpp"
#include "debug.hpp"

using namespace std;
using namespace TemplateObjects;
using namespace Interpreter;

void ASSERT_MAIN_THREAD(string funcName) {
    if(Interpreter::MainThreadID != nullptr && *Interpreter::MainThreadID != this_thread::get_id()) \
        throw ScribbleErr{0, 0, "Function '" + funcName + "' can only be called from main thread", ERR_TYPE::ILLEGAL_CALL};
}

TemplateObjects::GameObject::GameObject() {
    X_VAR_INDEX = newVariable<SCRIBBLE_FLOAT_REP>("x", EVAL_RES_TYPE::Float, 0);
    Y_VAR_INDEX = newVariable<SCRIBBLE_FLOAT_REP>("y", EVAL_RES_TYPE::Float, 0);
    WIDTH_VAR_INDEX = newVariable<SCRIBBLE_FLOAT_REP>("width", EVAL_RES_TYPE::Float, OBJECT_DEFAULT_WIDTH);
    HEIGHT_VAR_INDEX = newVariable<SCRIBBLE_FLOAT_REP>("height", EVAL_RES_TYPE::Float, OBJECT_DEFAULT_HEIGHT);
    ROTATION_VAR_INDEX = newVariable<SCRIBBLE_FLOAT_REP>("rotation", EVAL_RES_TYPE::Float, 0);
    VISIBLE_VAR_INDEX = newVariable<bool>("x", EVAL_RES_TYPE::Bool, true);
    COLORR_VAR_INDEX = newVariable<SCRIBBLE_NUM_REP>("color_r", EVAL_RES_TYPE::Num, 255);
    COLORG_VAR_INDEX = newVariable<SCRIBBLE_NUM_REP>("color_g", EVAL_RES_TYPE::Num, 255);
    COLORB_VAR_INDEX = newVariable<SCRIBBLE_NUM_REP>("color_b", EVAL_RES_TYPE::Num, 255);
    COLORA_VAR_INDEX = newVariable<SCRIBBLE_NUM_REP>("color_a", EVAL_RES_TYPE::Num, 255);

    auto defaultIcon = make_shared<sf::RectangleShape>();
    defaultIcon->setSize({OBJECT_DEFAULT_WIDTH, OBJECT_DEFAULT_HEIGHT});
    this->icon = defaultIcon;
    isShape = true;
}

TemplateObjects::GameObject::GameObject(GameObject* other) : GameObject() {
    // copy each value over from the other object
    for(auto &i : variables) {
        switch(i.second.type) {
            case EVAL_RES_TYPE::Num:
                *(SCRIBBLE_NUM_REP*)i.second.value.get() = *(SCRIBBLE_NUM_REP*) other->GetValue(i.first).value.get();
                break;
            case EVAL_RES_TYPE::Float:
                *(SCRIBBLE_FLOAT_REP*)i.second.value.get() = *(SCRIBBLE_FLOAT_REP*) other->GetValue(i.first).value.get();
                break;
            case EVAL_RES_TYPE::Bool:
                *(bool*)i.second.value.get() = *(bool*) other->GetValue(i.first).value.get();
                break;
            default:
                log("WARNING: Scribble developer screwed up, Object clone resulted in unexpected variable type being cloned");
                break;
        }
    }
}

AnyValue TemplateObjects::GameObject::CallFunction(string name, vector<AnyValue> args) {
    if(name == "draw") {
        ASSERT_MAIN_THREAD("draw");
        
        Graphics::drawObj(this);
        return AnyValue{{}, nullptr, EVAL_RES_TYPE::None};
    } 
    else if(name == "setColor") {
        if(args.size() < 3 || args.size() > 4) throw ScribbleErr{0, 0, "setColor expected 3-4 args: (r, g, b, a=255)", ERR_TYPE::INVALID_FUN_CALL};

        try {
            int r = Utils::extractNumValue(args[0], nullptr);
            int g = Utils::extractNumValue(args[1], nullptr);
            int b = Utils::extractNumValue(args[2], nullptr);

            if(args.size() > 3) {
                int a = Utils::extractNumValue(args[3], nullptr);
                setColor(r, g, b, a);
            } else {
                setColor(r, g, b);
            }
        } catch(ScribbleErr &e) {
            throw ScribbleErr{0,0,"Incorrect vartype passed: "+e.msg,ERR_TYPE::INVALID_FUN_CALL};
        }
        
        return AnyValue{{}, nullptr, EVAL_RES_TYPE::None};   
    } 
    else if(name == "setIcon") {
        if(args.size() != 1) 
            throw ScribbleErr{0, 0, "setIcon expected 1 arg: (iconPath: string)", ERR_TYPE::INVALID_FUN_CALL};
        if(Utils::isMatrix(args[0]))
            throw ScribbleErr{0, 0, "Expected singular value, got collection", ERR_TYPE::INVALID_FUN_CALL};
        if(args[0].type != EVAL_RES_TYPE::String) 
            throw ScribbleErr{0, 0, "Expected string arg", ERR_TYPE::INVALID_FUN_CALL};

        string path = *(string*)args[0].value.get();

        if(!loadedTexture.loadFromFile(path))
            throw ScribbleErr{0, 0, "Unable to load " + path, ERR_TYPE::INVALID_FUN_CALL};

        // update the sprite to use the new loaded texture
        if(isShape)
            icon = make_shared<sf::Sprite>(loadedTexture);

        // change sprite size to texture pixel size
        *(SCRIBBLE_FLOAT_REP*)variables[WIDTH_VAR_INDEX].second.value.get() = loadedTexture.getSize().x;
        *(SCRIBBLE_FLOAT_REP*)variables[HEIGHT_VAR_INDEX].second.value.get() = loadedTexture.getSize().y;
        isShape = false; // we're a sprite now, not a shape
        return AnyValue{{}, nullptr, EVAL_RES_TYPE::None};
    } 
    else if(name == "isTouching") {
        if(args.size() != 1)
            throw ScribbleErr{0, 0, "isTouching expected 1 arg: (iconPath: GameObject)", ERR_TYPE::INVALID_FUN_CALL};
        if(Utils::isMatrix(args[0]))
            throw ScribbleErr{0, 0, "Expected singular value, got collection", ERR_TYPE::INVALID_FUN_CALL};
        if(args[0].type != EVAL_RES_TYPE::GameObject)
            throw ScribbleErr{0, 0, "Expected GameObject arg", ERR_TYPE::INVALID_FUN_CALL};

        GameObject* other = (GameObject*)args[0].value.get();

        sf::FloatRect thisBounds;
        sf::FloatRect otherBounds;

        // determine what we need to cast the icons to for this object and the other
        if(isShape)
            thisBounds = ((sf::RectangleShape*)icon.get())->getGlobalBounds();
        else
            thisBounds = ((sf::Sprite*)icon.get())->getGlobalBounds();

        if(other->isShape)
            otherBounds = ((sf::RectangleShape*)other->icon.get())->getGlobalBounds();
        else
            otherBounds = ((sf::Sprite*)other->icon.get())->getGlobalBounds();

        // if there is an itersection, the two objects are touching
        bool touching = false;
        if(thisBounds.findIntersection(otherBounds))
            touching = true;

        return AnyValue{{1}, make_shared<bool>(touching), EVAL_RES_TYPE::Bool};
    } 
    // else if(name == "setPointCount") {
    //     if(args.size() != 1)
    //         throw ScribbleErr{0, 0, "isTouching expected 1 arg: (iconPath: num)", ERR_TYPE::INVALID_FUN_CALL};

    //     int numPoints;
    //     try {
    //         numPoints = Utils::extractNumValue(args[0], nullptr);
    //     } catch(ScribbleErr &e) {
    //         throw ScribbleErr{0,0,"Incorrect vartype passed: "+e.msg,ERR_TYPE::INVALID_FUN_CALL};
    //     }

    //     if(!isShape) {
    //         // icon = 
    //     }
    // }

    throw ScribbleErr{0, 0, "Function name not found for Object: '" + name + "'", ERR_TYPE::INVALID_FUN_CALL};
    return AnyValue{};
}

AnyValue TemplateObjects::GameObject::GetValue(string name) {
    for(auto &i : variables) {
        if(i.first == name)
            return i.second;
    }

    throw ScribbleErr{0, 0, "Object does not have member '" + name + "'", ERR_TYPE::INVALID_SYMBOL};
    return AnyValue{};
}

void TemplateObjects::GameObject::setColor(int r, int g, int b, int a) {
    r = clamp(r, 0, 255);
    g = clamp(g, 0, 255);
    b = clamp(b, 0, 255);
    a = clamp(a, 0, 255);

    *(SCRIBBLE_NUM_REP*)variables[COLORR_VAR_INDEX].second.value.get() = r;
    *(SCRIBBLE_NUM_REP*)variables[COLORG_VAR_INDEX].second.value.get() = g;
    *(SCRIBBLE_NUM_REP*)variables[COLORB_VAR_INDEX].second.value.get() = b;
    *(SCRIBBLE_NUM_REP*)variables[COLORA_VAR_INDEX].second.value.get() = a;
}

void TemplateObjects::GameObject::updateIcon() {
    float x = *(SCRIBBLE_FLOAT_REP*)variables[X_VAR_INDEX].second.value.get();
    float y = *(SCRIBBLE_FLOAT_REP*)variables[Y_VAR_INDEX].second.value.get();
    float width = *(SCRIBBLE_FLOAT_REP*)variables[WIDTH_VAR_INDEX].second.value.get();
    float height = *(SCRIBBLE_FLOAT_REP*)variables[HEIGHT_VAR_INDEX].second.value.get();
    float rot = *(SCRIBBLE_FLOAT_REP*)variables[ROTATION_VAR_INDEX].second.value.get();
    int r = *(SCRIBBLE_NUM_REP*)variables[COLORR_VAR_INDEX].second.value.get();
    int g = *(SCRIBBLE_NUM_REP*)variables[COLORG_VAR_INDEX].second.value.get();
    int b = *(SCRIBBLE_NUM_REP*)variables[COLORB_VAR_INDEX].second.value.get();
    int a = *(SCRIBBLE_NUM_REP*)variables[COLORA_VAR_INDEX].second.value.get();

    if(isShape) {
        auto iconShape = (sf::RectangleShape*)icon.get();
        iconShape->setPosition({x, y});
        iconShape->setSize({width, height});
        iconShape->setFillColor(sf::Color(r, g, b, a));
        iconShape->setRotation(sf::degrees(rot));
    } else {
        auto iconSprite = (sf::Sprite*)icon.get();
        iconSprite->setPosition({x, y});
        iconSprite->setScale({width/(float)loadedTexture.getSize().x, height/(float)loadedTexture.getSize().y});
        iconSprite->setColor(sf::Color(r, g, b, a));
        iconSprite->setRotation(sf::degrees(rot));
    }
}