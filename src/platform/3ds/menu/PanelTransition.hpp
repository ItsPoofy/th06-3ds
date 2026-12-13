#pragma once
#include "platform/3ds/menu/MenuTiming.hpp"
#include <optional>

template <class Snapshot, class Key = int> struct CtrPanelTransition
{
    Snapshot current{}, previous{};
    std::optional<Key> key;
    int frame = CtrMenuTiming::Frames;
    bool changed = false;
    bool animateFirstCapture = false;
    void Reset()
    {
        key.reset();
        frame = CtrMenuTiming::Frames;
        changed = false;
        animateFirstCapture = false;
    }
    void StartFromEmpty()
    {
        Reset();
        current = {};
        previous = {};
        animateFirstCapture = true;
    }
    void Capture(Key next, const Snapshot &snapshot)
    {
        if (!key || next != *key)
        {
            previous = current;
            frame = key || animateFirstCapture ? 0 : CtrMenuTiming::Frames;
            key = next;
            changed = true;
            animateFirstCapture = false;
        }
        current = snapshot;
    }
    void AdvancePresentedFrame()
    {
        if (!changed && frame < CtrMenuTiming::Frames)
            ++frame;
        changed = false;
    }
    float Progress() const { return CtrMenuTiming::Progress(frame); }
};
