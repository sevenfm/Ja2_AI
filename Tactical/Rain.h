#ifndef ___RAIN_H___
#define ___RAIN_H___

BOOLEAN IsItAllowedToRenderRain();
void RenderRain();
void ResetRain();

// Gemini: canonical declaration (moved from ad-hoc .cpp externs)
extern INT8 gbCurrentRainIntensity;

#endif