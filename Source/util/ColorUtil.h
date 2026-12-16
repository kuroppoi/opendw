#ifndef __COLOR_UTIL_H__
#define __COLOR_UTIL_H__

#include "math/Color.h"

namespace opendw::color_util
{

ax::Color3B multiply(const ax::Color3B& left, const ax::Color3B& right);

ax::Color3B lerpColor(const ax::Color3B& from, const ax::Color3B& to, float alpha, bool forceStep = false);
ax::Color3B saturate(const ax::Color3B& color, float alpha);

ax::Color3B hexToColor(const std::string& hex);
ax::Color4B hexToColor4(const std::string& hex);

ax::Color3B rgbToColor(int rgb);
ax::Color4B rgbaToColor(int rgba);

ax::Color4B randomColorRanged(const ax::Color4B& base, const ax::Color4B& range);

}  // namespace opendw::color_util

#endif  // __COLOR_UTIL_H__
