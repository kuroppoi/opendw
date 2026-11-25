#include "GameCommandPostNotification.h"

USING_NS_AX;

namespace opendw
{

void GameCommandPostNotification::run()
{
    auto name  = _data[0].asString();
    auto& data = _data[1];
    std::string description;

    switch (data.getTypeFamily())
    {
    case Value::Type::NONE:
    case Value::Type::INTEGER:
    case Value::Type::FLOAT:
    case Value::Type::DOUBLE:
    case Value::Type::BOOLEAN:
    case Value::Type::STRING:
        description = data.asString();
        break;
    default:
        description = data.getDescription();
        break;
    }

    AXLOGI("[GameCommandPostNotification] Notification received: {} > {}", name, description);
    Director::getInstance()->getEventDispatcher()->dispatchCustomEvent(name, &data);
}

}  // namespace opendw
