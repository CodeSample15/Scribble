#include "runtime/templates.hpp"
#include "utils/helpers.hpp"
#include "err.hpp"

using namespace std;

TemplateObjects::Prefab::Prefab(string objName) {
    type = "UNDEFINED"; // default type if the variable is not assigned. SHOULD NOT create issues because the Scribble interpreter should catch the incorrect prefab name before constructing this

    // attempt to find the requested object name and throws an error if not
    auto search = definedPrefabs.find(objName);
    if(search == definedPrefabs.end()) throw ScribbleErr{0,0,"Prefab does not exist",ERR_TYPE::UNKNOWN_DTYPE};

    type = objName;
    variables = search->second.first;
    functions = search->second.second;
}

TemplateObjects::Prefab::Prefab(Prefab* other) {
    SymbolTableValues variablesCopy;
    for(auto const& [name, otherAnyVal] : other->variables) {
        Interpreter::AnyValue copiedVal;
        copiedVal.type = otherAnyVal.type;
        copiedVal.dimension = otherAnyVal.dimension;

        if(otherAnyVal.dimension.size() == 1 && otherAnyVal.dimension[0] == 1)
            copiedVal.value = Utils::duplicateValue(otherAnyVal.type, otherAnyVal.value);
        else
            copiedVal.value = Utils::duplicateMatrix(otherAnyVal.dimension, otherAnyVal.type, otherAnyVal.value);
        
        variablesCopy.push_back({name, copiedVal});
    }

    functions = other->functions;
}