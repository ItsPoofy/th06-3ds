#include "gameplay/EffectManager.hpp"

#include <cmath>
#include <iterator>

#include "animation/AnmManager.hpp"
#include "core/Chain.hpp"
#include "core/ChainPriorities.hpp"
#include "gameplay/GameManager.hpp"
#include "core/Rng.hpp"
#include "core/ZunResult.hpp"
#include "core/utils.hpp"

EffectManager g_EffectManager;

static ChainElem g_EffectManagerCalcChain;
static ChainElem g_EffectManagerDrawChain;

static const EffectInfo g_Effects[20] = {
    {ANM_SCRIPT_BULLET4_SPAWN_BUBBLE_EXPLOSION_SMALL, NULL},
    {ANM_SCRIPT_BULLET4_SPAWN_BUBBLE_EXPLOSION_SPIRAL, NULL},
    {ANM_SCRIPT_BULLET4_SPAWN_BUBBLE_EXPLOSION_NORMAL, NULL},
    {ANM_SCRIPT_BULLET4_SPAWN_GLOW_1, EffectManager::EffectCallbackRandomSplashBig},
    {ANM_SCRIPT_BULLET4_SPAWN_WHITE_PARTICLE, EffectManager::EffectCallbackRandomSplash},
    {ANM_SCRIPT_BULLET4_SPAWN_RED_PARTICLE, EffectManager::EffectCallbackRandomSplash},
    {ANM_SCRIPT_BULLET4_SPAWN_GREEN_PARTICLE, EffectManager::EffectCallbackRandomSplash},
    {ANM_SCRIPT_BULLET4_SPAWN_BLUE_PARTICLE, EffectManager::EffectCallbackRandomSplash},
    {ANM_SCRIPT_BULLET4_SPAWN_WHITE_PARTICLE_SMALL, EffectManager::EffectCallbackRandomSplash},
    {ANM_SCRIPT_BULLET4_SPAWN_RED_PARTICLE_SMALL, EffectManager::EffectCallbackRandomSplash},
    {ANM_SCRIPT_BULLET4_SPAWN_GREEN_PARTICLE_SMALL, EffectManager::EffectCallbackRandomSplash},
    {ANM_SCRIPT_BULLET4_SPAWN_BLUE_PARTICLE_SMALL, EffectManager::EffectCallbackRandomSplash},
    {ANM_SCRIPT_BULLET4_SCRIPT_17, NULL},
    {ANM_SCRIPT_BULLET4_SCRIPT_18, EffectManager::EffectUpdateCallback4},
    {ANM_SCRIPT_BULLET4_SCRIPT_18, EffectManager::EffectUpdateCallback4},
    {ANM_SCRIPT_BULLET4_SCRIPT_18, EffectManager::EffectUpdateCallback4},
    {ANM_SCRIPT_EFFECTS_SPELLCARD_BACKGROUND, NULL},
    {ANM_SCRIPT_BULLET4_SPAWN_GLOW_2, EffectManager::EffectCallbackAttract},
    {ANM_SCRIPT_BULLET4_SPAWN_GLOW_3, EffectManager::EffectCallbackAttractSlow},
    {ANM_SCRIPT_BULLET4_SCRIPT_19, EffectManager::EffectCallbackStill},
};

EffectManager::EffectManager()
{
    this->Reset();
}

void EffectManager::Reset()
{
    memset(this, 0, sizeof(*this));
}

i32 EffectManager::EffectCallbackRandomSplash(Effect *effect)
{
    if (effect->timer == 0 && effect->timer.HasTicked())
    {
        effect->unk_11c.x = (g_Rng.GetRandomF32ZeroToOne() * 256.0f - 128.0f) / 12.0f;
        effect->unk_11c.y = (g_Rng.GetRandomF32ZeroToOne() * 256.0f - 128.0f) / 12.0f;
        effect->unk_11c.z = 0.0f;

        effect->unk_128 = -effect->unk_11c / 19.0f;
    }

    effect->pos1 += effect->unk_11c * g_Supervisor.effectiveFramerateMultiplier;
    effect->unk_11c += effect->unk_128 * g_Supervisor.effectiveFramerateMultiplier;

    return EFFECT_CALLBACK_RESULT_DONE;
}

i32 EffectManager::EffectCallbackRandomSplashBig(Effect *effect)
{
    if (effect->timer == 0 && effect->timer.HasTicked())
    {
        effect->unk_11c.x = (g_Rng.GetRandomF32ZeroToOne() * 256.0f - 128.0f) * 4.0f / 33.0f;
        effect->unk_11c.y = (g_Rng.GetRandomF32ZeroToOne() * 256.0f - 128.0f) * 4.0f / 33.0f;
        effect->unk_11c.z = 0.0f;

        effect->unk_128 = -effect->unk_11c / 20.0f;
    }

    effect->pos1 += effect->unk_11c * g_Supervisor.effectiveFramerateMultiplier;
    effect->unk_11c += effect->unk_128 * g_Supervisor.effectiveFramerateMultiplier;

    return EFFECT_CALLBACK_RESULT_DONE;
}

i32 EffectManager::EffectCallbackStill(Effect *effect)
{
    effect->pos1 += effect->unk_11c * g_Supervisor.effectiveFramerateMultiplier;
    effect->unk_11c += effect->unk_128 * g_Supervisor.effectiveFramerateMultiplier;

    return EFFECT_CALLBACK_RESULT_DONE;
}

i32 EffectManager::EffectUpdateCallback4(Effect *effect)
{
    // The script sets pos2 after spawning. Only angle, radius and center
    // change during the orbit, so normalize the basis on the first tick.
    if (effect->timer == 0 && effect->timer.HasTicked())
    {
        effect->pos2.getNormalized(effect->orbitAxis);
        const auto &axis = effect->orbitAxis;
        ZunVec3 perpendicular(axis.y - axis.z * 0.0f, axis.z * 0.0f - axis.x,
                              axis.x * 0.0f - axis.y * 0.0f);
        perpendicular.getNormalized(effect->orbitDirection);
    }

    const float sine = ZUN_SINF(effect->angleRelated);
    ZunVec4 rotation;
    rotation.x = effect->orbitAxis.x * sine;
    rotation.y = effect->orbitAxis.y * sine;
    rotation.z = effect->orbitAxis.z * sine;
    rotation.w = ZUN_COSF(effect->angleRelated);
    ZunMatrix transform;
    transform.FromQuaternion(rotation);
    ZunVec3 posOffset = transform * (effect->orbitDirection * effect->unk_15c);
    posOffset.z *= 6.0f;

    effect->pos1 = posOffset + effect->position;

    if (effect->unk_17a)
    {
        effect->unk_17b++;

        if (effect->unk_17b >= 16)
        {
            return EFFECT_CALLBACK_RESULT_STOP;
        }

        const float alpha = 1.0f - effect->unk_17b / 16.0f;
        effect->vm.color = COLOR_SET_ALPHA3(effect->vm.color, (i32)(alpha * 255.0f));

        effect->vm.scaleY = 2.0f - alpha;
        effect->vm.scaleX = effect->vm.scaleY;
    }

    return EFFECT_CALLBACK_RESULT_DONE;
}

i32 EffectManager::EffectCallbackAttract(Effect *effect)
{
    f32 angle;

    if (effect->timer == 0 && effect->timer.HasTicked())
    {
        effect->position = effect->pos1;

        angle = g_Rng.GetRandomF32ZeroToOne() * ZUN_2PI - ZUN_PI;
        effect->pos2.x = ZUN_COSF(angle);
        effect->pos2.y = ZUN_SINF(angle);
        effect->pos2.z = 0.0;
    }

    angle = 256.0f - effect->timer.AsFramesFloat() * 256.0f / 60.0f;

    effect->pos1 = effect->pos2 * angle + effect->position;

    return EFFECT_CALLBACK_RESULT_DONE;
}

i32 EffectManager::EffectCallbackAttractSlow(Effect *effect)
{
    f32 angle;

    if (effect->timer == 0 && effect->timer.HasTicked())
    {
        effect->position = effect->pos1;

        angle = g_Rng.GetRandomF32ZeroToOne() * ZUN_2PI - ZUN_PI;
        effect->pos2.x = ZUN_COSF(angle);
        effect->pos2.y = ZUN_SINF(angle);
        effect->pos2.z = 0.0;
    }

    angle = 256.0f - effect->timer.AsFramesFloat() * 256.0f / 240.0f;

    effect->pos1 = effect->pos2 * angle + effect->position;

    return EFFECT_CALLBACK_RESULT_DONE;
}

Effect *EffectManager::SpawnParticles(i32 effectIdx, const ZunVec3 *pos, i32 count, ZunColor color)
{
    constexpr unsigned capacity = std::size(effects) - 1;
    const unsigned result = occupied.SpawnBurst<capacity>(nextIndex, count, [&](unsigned index) {
        auto *effect = &effects[index];
        effect->inUseFlag = 1;
#ifdef __3DS__
        ++effect->spawnGeneration;
#endif
        effect->effectId = effectIdx;
        effect->pos1 = *pos;

        g_AnmManager->SetAndExecuteScriptIdx(&effect->vm, g_Effects[effectIdx].anmIdx);

        effect->vm.color = color;
        effect->updateCallback = g_Effects[effectIdx].updateCallback;
        effect->timer.InitializeForPopup();
        effect->unk_17a = 0;
        effect->unk_17b = 0;
    });
    return &effects[result];
}

ChainCallbackResult EffectManager::OnUpdate(EffectManager *mgr)
{
    mgr->activeEffects = 0;
    decltype(mgr->occupied)::Cursor slots(mgr->occupied);
    for (unsigned index = slots.Next(); index < std::size(mgr->effects); index = slots.Next())
    {
        auto *effect = &mgr->effects[index];
        if (effect->inUseFlag == 0)
        {
            mgr->occupied.Exclude(index);
            continue;
        }

        mgr->activeEffects++;
        if (effect->updateCallback != NULL && (effect->updateCallback)(effect) != EFFECT_CALLBACK_RESULT_DONE)
        {
            effect->inUseFlag = 0;
        }

        if (g_AnmManager->TickParticle(&effect->vm) != 0)
        {
            effect->inUseFlag = 0;
        }

        effect->timer.Tick();
        if (effect->inUseFlag == 0)
            mgr->occupied.Exclude(index);
    }

    return CHAIN_CALLBACK_RESULT_CONTINUE;
}

ChainCallbackResult EffectManager::OnDraw(EffectManager *mgr)
{
#ifdef __3DS__
    const AnmVm *run[64];
    unsigned count = 0;
    const auto flush = [&] {
        if (count)
            g_AnmManager->DrawEffectRun(run, count);
        count = 0;
    };
    const bool buffered = !(g_Supervisor.cfg.opts & (1u << GCOS_DONT_USE_VERTEX_BUF));
#endif
    decltype(mgr->occupied)::Cursor slots(mgr->occupied);
    for (unsigned index = slots.Next(); index < std::size(mgr->effects); index = slots.Next())
    {
        auto *effect = &mgr->effects[index];
        if (effect->inUseFlag == 0)
        {
            continue;
        }

        effect->vm.pos = effect->pos1;
#ifdef __3DS__
        const auto &vm = effect->vm;
        if (!vm.flags.isVisible || !vm.flags.flag1 || !vm.color)
            continue;
        // Random frame variants still share their texture and draw state.
        if (buffered && !vm.flags.anchor && !vm.ctrTextHeight && (vm.color >> 24))
        {
            if (count && (vm.sprite->sourceFileIndex != run[0]->sprite->sourceFileIndex ||
                          !vm.flags.SameDrawState(run[0]->flags)))
                flush();
            run[count++] = &vm;
            if (count == std::size(run))
                flush();
            continue;
        }
        flush();
#endif
        g_AnmManager->Draw3(&effect->vm);
    }
#ifdef __3DS__
    flush();
#endif
    return CHAIN_CALLBACK_RESULT_CONTINUE;
}

ZunResult EffectManager::AddedCallback(EffectManager *mgr)
{
    mgr->Reset();
    switch (g_GameManager.currentStage)
    {
    case 0:
    case 1:
        if (g_AnmManager->LoadAnm(ANM_FILE_EFFECTS, "data/eff01.anm", ANM_OFFSET_EFFECTS) != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }
        break;
    case 2:
        if (g_AnmManager->LoadAnm(ANM_FILE_EFFECTS, "data/eff02.anm", ANM_OFFSET_EFFECTS) != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }
        break;
    case 3:
        if (g_AnmManager->LoadAnm(ANM_FILE_EFFECTS, "data/eff03.anm", ANM_OFFSET_EFFECTS) != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }
        break;
    case 4:
        if (g_AnmManager->LoadAnm(ANM_FILE_EFFECTS, "data/eff04.anm", ANM_OFFSET_EFFECTS) != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }
        break;
    case 5:
        if (g_AnmManager->LoadAnm(ANM_FILE_EFFECTS, "data/eff05.anm", ANM_OFFSET_EFFECTS) != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }
        break;
    case 6:
        if (g_AnmManager->LoadAnm(ANM_FILE_EFFECTS, "data/eff05.anm", ANM_OFFSET_EFFECTS) != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }
        break;
    case 7:
        if (g_AnmManager->LoadAnm(ANM_FILE_EFFECTS, "data/eff04.anm", ANM_OFFSET_EFFECTS) != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }
        break;
    }
    return ZUN_SUCCESS;
}

ZunResult EffectManager::DeletedCallback(EffectManager *p)
{
    g_AnmManager->ReleaseAnm(ANM_FILE_EFFECTS);

    return ZUN_SUCCESS;
}

ZunResult EffectManager::RegisterChain()
{
    EffectManager *mgr = &g_EffectManager;
    mgr->Reset();

    g_EffectManagerCalcChain.callback = (ChainCallback)mgr->OnUpdate;
    g_EffectManagerCalcChain.addedCallback = NULL;
    g_EffectManagerCalcChain.deletedCallback = NULL;
    g_EffectManagerCalcChain.addedCallback = (ChainAddedCallback)mgr->AddedCallback;
    g_EffectManagerCalcChain.deletedCallback = (ChainAddedCallback)mgr->DeletedCallback;
    g_EffectManagerCalcChain.arg = mgr;

    if (g_Chain.AddToCalcChain(&g_EffectManagerCalcChain, TH_CHAIN_PRIO_CALC_EFFECTMANAGER))
    {
        return ZUN_ERROR;
    }

    g_EffectManagerDrawChain.callback = (ChainCallback)mgr->OnDraw;
    g_EffectManagerDrawChain.addedCallback = NULL;
    g_EffectManagerDrawChain.deletedCallback = NULL;
    g_EffectManagerDrawChain.arg = mgr;
    g_Chain.AddToDrawChain(&g_EffectManagerDrawChain, TH_CHAIN_PRIO_DRAW_EFFECTMANAGER);

    return ZUN_SUCCESS;
}

void EffectManager::CutChain()
{
    g_Chain.Cut(&g_EffectManagerCalcChain);
    g_Chain.Cut(&g_EffectManagerDrawChain);
}
