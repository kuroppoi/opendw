#include "StringUtil.h"

namespace opendw::string_util
{

std::string toUpperCase(const std::string& string)
{
    std::string result = string;

    for (size_t i = 0; i < result.length(); i++)
    {
        result[i] = std::toupper(result[i]);
    }

    return result;
}

std::string toLowerCase(const std::string& string)
{
    std::string result = string;

    for (size_t i = 0; i < result.length(); i++)
    {
        result[i] = std::tolower(result[i]);
    }

    return result;
}

}  // namespace opendw::string_util
