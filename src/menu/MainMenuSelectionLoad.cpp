#include "menu/MainMenu.hpp"
#include "menu/MenuSupport.hpp"
#include "core/GameErrorContext.hpp"
#include "gameplay/GameManager.hpp"
#include "core/Supervisor.hpp"
#include "core/utils.hpp"
#include "core/i18n.hpp"
#ifdef __3DS__
#include "practice/Session.hpp"
#endif

ChainCallbackResult MainMenu::UpdateSelectionLoad()
{
    auto *menu = this;
    int i;

    if (menu->stateTimer == MenuDuration(60))
    {
        if (LoadDiffCharSelect(menu) != ZUN_SUCCESS)
        {
            g_GameErrorContext.Log(TH_ERR_MAINMENU_LOAD_SELECT_SCREEN_FAILED);
            g_Supervisor.curState = SUPERVISOR_STATE_EXITSUCCESS;
            return CHAIN_CALLBACK_RESULT_CONTINUE_AND_REMOVE_JOB;
        }
        menu->gameState = STATE_DIFFICULTY_SELECT;
#ifdef __3DS__
        if (g_GameManager.isInPracticeMode && Practice::Current().mode == Practice::Mode::None)
            menu->gameState = STATE_PRACTICE_TYPE;
        menu->stateTimer = 0;
#endif
        menu->minimumOpacity = 0;
        menu->framesInactive = menu->framesActive;
        menu->framesActive = 0;
        if (g_GameManager.difficulty < 4)
        {
            for (i = 0; i < ARRAY_SIZE_SIGNED(menu->vm); i++)
            {
                menu->vm[i].pendingInterrupt = 6;
            }
            menu->cursor = g_Supervisor.cfg.defaultDifficulty;
        }
        else
        {
            for (i = 0; i < ARRAY_SIZE_SIGNED(menu->vm); i++)
            {
                menu->vm[i].pendingInterrupt = 18;
            }
            menu->cursor = 0;
        }
    }
    else
    {
        return CHAIN_CALLBACK_RESULT_CONTINUE;
    }

    return CHAIN_CALLBACK_RESULT_CONTINUE;
}
