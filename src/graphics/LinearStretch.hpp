#pragma once
#include <SDL2/SDL.h>

// Produces the same pixels as SDL_SoftStretchLinear. Text rendering scales its doubled
// resolution by exactly one half, where SDL's weights reduce to byte averages.
int LinearStretch(SDL_Surface *source, const SDL_Rect *sourceRect, SDL_Surface *destination,
                  const SDL_Rect *destinationRect);
