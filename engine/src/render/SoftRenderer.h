// SoftRenderer.h - rasterizador por software da DrawList (usado em testes e capturas).
// Produz o mesmo resultado esperado do GLRenderer: amostragem nearest + alpha blending.
#pragma once
#include <map>
#include <string>

#include "DrawList.h"
#include "Image.h"

namespace mg {

class SoftRenderer {
public:
    void render(const DrawList& list, int w, int h, std::vector<uint8_t>& rgba);
private:
    std::map<std::string, Image> cache_;
};

} // namespace mg
