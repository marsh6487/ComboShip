#include "CustomMessageManager.h"
#include "combo/gameplay/medallion/FormChoice.h"
#include "soh/ShipInit.hpp"
#include "soh/Enhancements/game-interactor/GameInteractor.h"

namespace {
void OpenFormChoiceText(u16* text, bool* fromTable) {
    if (!text || !fromTable || *text != FORM_CHOICE_TEXT_ID)
        return;
    const int kind = FormChoice_CurrentKind();
    if (!kind)
        return;
    const std::string body =
        std::string(FormChoice_Title(kind)) + "\x01\x1B\x05\x42" + FormChoice_FullLabel(kind) + "\x01" +
        (FormChoice_RemovesAppearance() ? "Remove its appearance" : FormChoice_AppearanceLabel(kind)) + "\x05\x40";
    CustomMessage message(body);
    message.AutoFormat();
    message.LoadIntoFont();
    *fromTable = false;
}
void RegisterFormChoiceText() {
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnOpenText>(OpenFormChoiceText);
}
RegisterShipInitFunc registerFormChoiceText(RegisterFormChoiceText);
} // namespace
