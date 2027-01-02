#pragma once

/* Private native choice box. Each game owns its own pending runtime state. */
#define FORM_CHOICE_TEXT_ID 0x3FED

enum FormChoiceKind {
    FORM_CHOICE_NONE = 0,
    FORM_CHOICE_WATER = 1,
    FORM_CHOICE_LIGHT,
    FORM_CHOICE_SPIRIT,
    FORM_CHOICE_WIND,
    FORM_CHOICE_SHADOW,
    FORM_CHOICE_FIRE,
    FORM_CHOICE_GERUDO
};

enum FormChoiceDecision { FORM_CHOICE_CANCEL = -1, FORM_CHOICE_FULL = 0, FORM_CHOICE_APPEARANCE = 1 };
enum FormChoiceQuestResult { FORM_CHOICE_QUEST_REJECTED = -1, FORM_CHOICE_QUEST_DISABLED, FORM_CHOICE_QUEST_QUEUED };

static inline const char* FormChoice_Title(int kind) {
    switch (kind) {
        case FORM_CHOICE_WATER:
            return "Become the Hydromancer?";
        case FORM_CHOICE_LIGHT:
            return "Become the Luminary?";
        case FORM_CHOICE_SPIRIT:
            return "Become the Soulweaver?";
        case FORM_CHOICE_WIND:
            return "Become the Zephyr?";
        case FORM_CHOICE_SHADOW:
            return "Become the Nightstalker?";
        case FORM_CHOICE_FIRE:
            return "Become the Pyreborn?";
        case FORM_CHOICE_GERUDO:
            return "Assume the Gerudo form?";
        default:
            return "";
    }
}

static inline const char* FormChoice_FullLabel(int kind) {
    return kind == FORM_CHOICE_GERUDO ? "Wield the twin blades" : "Awaken its power";
}

static inline const char* FormChoice_AppearanceLabel(int kind) {
    return kind == FORM_CHOICE_GERUDO ? "Wear the Gerudo guise" : "Wear its appearance";
}

#ifdef __cplusplus
extern "C" {
#endif
/* 0 unless the native local player is holding our private choice box. */
int FormChoice_CurrentKind(void);
int FormChoice_RemovesAppearance(void);
/* Called by the native quest page; open the textbox only after unpause. */
struct PlayState;
int FormChoice_QueueQuest(struct PlayState* play, int item);
#ifdef __cplusplus
}
#endif
