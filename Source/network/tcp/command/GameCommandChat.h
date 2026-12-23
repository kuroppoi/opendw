#ifndef __GAME_COMMAND_CHAT_H__
#define __GAME_COMMAND_CHAT_H__

#include "network/tcp/command/GameCommand.h"

namespace opendw
{

/*
 * CLASS: GameCommandChat : GameCommand @ 0x10031B680
 */
class GameCommandChat : public GameCommand
{
public:
    /* FUNC: GameCommandChat::run @ 0x100135AB0 */
    void run() override;

    /* FUNC: GameCommandChat::collection @ 0x100135A6E */
    bool isCollection() const override { return true; }

    /* FUNC: GameCommandChat::validArrayDataDescriptor @ 0x100135A84 */
    const char* getDataDescriptor() const override { return "NS[S]?"; }
};

}  // namespace opendw

#endif  // __GAME_COMMAND_CHAT_H__
