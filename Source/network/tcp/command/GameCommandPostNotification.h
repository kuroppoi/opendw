#ifndef __GAME_COMMAND_POST_NOTIFICATION_H__
#define __GAME_COMMAND_POST_NOTIFICATION_H__

#include "network/tcp/command/GameCommand.h"

namespace opendw
{

/*
 * CLASS: GameCommandPostNotification : GameCommand @ 0x10031C9E0
 */
class GameCommandPostNotification : public GameCommand
{
public:
    /* FUNC: GameCommandPostNotification::run @ 0x10014D081 */
    void run() override;

    /* FUNC: GameCommandPostNotification::validArrayDataDescriptor @ 0x10014D07 */
    const char* getDataDescriptor() const override { return "S."; }
};

}  // namespace opendw

#endif  // __GAME_COMMAND_POST_NOTIFICATION_H__
