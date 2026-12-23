#include "GameCommandChat.h"

#include "base/Player.h"
#include "entity/Entity.h"
#include "entity/EntityAnimatedAvatar.h"
#include "gui/GameGui.h"
#include "zone/WorldZone.h"

#define TYPE_CHAT    "c"
#define TYPE_EMOTE   "e"
#define TYPE_PRIVATE "p"

USING_NS_AX;

namespace opendw
{

void GameCommandChat::run()
{
    // TODO: implement think & speech bubbles

    auto* player = Player::getMain();
    auto* gui    = GameGui::getMain();
    auto* zone   = WorldZone::getMain();

    for (size_t i = 0; i < _data.size(); i++)
    {
        auto& data     = _data[i].asValueVector();
        auto entityId  = data[0].asInt();
        auto message   = data[1].asString();
        auto type      = data.size() == 3 ? data[2].asString() : TYPE_CHAT;
        Entity* entity = nullptr;
        std::string name;
        auto friendly = false;

        if (entityId == player->getEntityId())
        {
            entity   = player->getAvatar();
            name     = player->getUsername();
            friendly = true;
        }
        else
        {
            entity = zone->getEntityById(entityId);
            name   = entity ? entity->getEntityName() : "Unknown";
        }

        if (entity && (type == TYPE_EMOTE || !entity->isAvatar()))
        {
            entity->emote(message, Color3B::WHITE);
        }
        else
        {
            message = std::format("{}: {}", name, message);

            if (type == TYPE_CHAT)
            {
                // TODO: track followers for friendly chat

                if (friendly)
                {
                    gui->friendlyChat(message);
                }
                else
                {
                    gui->chat(message);
                }
            }
            else if (type == TYPE_PRIVATE)
            {
                gui->privateChat(message);
            }
        }
    }
}

}  // namespace opendw
