#include "GameCommandDialog.h"

#include "gui/GameGui.h"
#include "network/tcp/MessageIdent.h"
#include "GameManager.h"

USING_NS_AX;

namespace opendw
{

/* FUNC: 0x1001516A7 */
static void onDialogOk(Dialog* dialog)
{
    auto id    = dialog->getDialogId();
    auto input = dialog->getInputValues();
    GameManager::getInstance()->sendMessage(MessageIdent::DIALOG, id, input);
}

/* FUNC: 0x1001517CD */
static void onDialogCancel(Dialog* dialog)
{
    auto id = dialog->getDialogId();
    GameManager::getInstance()->sendMessage(MessageIdent::DIALOG, id, "cancel");
}

void GameCommandDialog::run()
{
    auto* gui = GameGui::getMain();
    gui->hideDialog();

    if (auto* dialog = gui->showDialog(_data[1].asValueMap()))
    {
        dialog->setDialogId(_data[0].asInt());
        dialog->setOkCallback(onDialogOk);
        dialog->setCancelCallback(onDialogCancel);
    }
}

}  // namespace opendw
