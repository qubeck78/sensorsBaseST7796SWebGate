#ifndef _AISCENE_H
#define _AISCENE_H

//describes weather as a text for the image generator, no esp32 dependencies here

#include <stddef.h>
#include <stdint.h>

#define AI_KIND_CLEAR       0
#define AI_KIND_FAIR        1
#define AI_KIND_CLOUDY      2
#define AI_KIND_OVERCAST    3
#define AI_KIND_DRIZZLE     4
#define AI_KIND_RAIN        5
#define AI_KIND_HEAVY_RAIN  6
#define AI_KIND_STORM       7
#define AI_KIND_SLEET       8
#define AI_KIND_SNOW        9
#define AI_KIND_FOG         10
#define AI_KINDS            11

#define AI_PHASE_NIGHT      0
#define AI_PHASE_DAWN       1
#define AI_PHASE_MORNING    2
#define AI_PHASE_MIDDAY     3
#define AI_PHASE_AFTERNOON  4
#define AI_PHASE_SUNSET     5
#define AI_PHASE_DUSK       6
#define AI_PHASES           7

#define AI_SEASONS          4   //winter, spring, summer, autumn
#define AI_SETTINGS         3   //nature, village, city

typedef struct _taiScene
{
  int kind;
  int phase;
  int season;
  int setting;

}taiScene;

//https://openweathermap.org/weather-conditions
int aiKindFromConditionId( int conditionId );

//all times in unix seconds
int aiPhaseFromTime( int64_t now, int64_t sunrise, int64_t sunset );

//month 0 - 11
int aiSeasonFromMonth( int month );

void aiScenePrompt( taiScene *scene, char *buf, size_t size );
void aiSceneFileName( taiScene *scene, char *buf, size_t size );

#endif
